#include "I2CTransfer.h"
#ifdef __AVR__
#include <util/atomic.h>
#endif

namespace {
// AVR cannot atomically read a 16-bit queue index or a 32-bit timestamp.
// Preserve the caller's interrupt state, including from inside Wire's ISR.
// On other cores the producer may run on another CPU.
template <typename T> T loadShared(const T& field)
{
#ifdef __AVR__
	T result;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { result = field; }
	return result;
#else
	return __atomic_load_n(&field, __ATOMIC_ACQUIRE);
#endif
}

template <typename T> void storeShared(T& field, T value)
{
#ifdef __AVR__
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { field = value; }
#else
	__atomic_store_n(&field, value, __ATOMIC_RELEASE);
#endif
}
}

I2CTransfer* I2CTransfer::classToUse = NULL;

I2CTransfer::I2CTransfer(Layout*) {}

#ifndef __AVR__
// Some Wire cores dispatch callbacks from another task. Keep the transfer
// alive until callbacks that obtained its address have finished.
static uint32_t activeReceivers = 0;

struct ReceiveScope
{
	ReceiveScope() { __atomic_add_fetch(&activeReceivers, 1, __ATOMIC_SEQ_CST); }
	~ReceiveScope() { __atomic_sub_fetch(&activeReceivers, 1, __ATOMIC_SEQ_CST); }
};
#endif

void I2CTransfer::end()
{
	if (port && loadShared(classToUse) == this)
	{
		port->onReceive(nullptr);
#ifdef __AVR__
		storeShared(classToUse, static_cast<I2CTransfer*>(nullptr));
#else
		__atomic_store_n(&classToUse, static_cast<I2CTransfer*>(nullptr), __ATOMIC_SEQ_CST);
		while (__atomic_load_n(&activeReceivers, __ATOMIC_SEQ_CST))
			yield();
#endif
	}
	port = nullptr;
	reset();
}

void I2CTransfer::begin(TwoWire& wire, const configST& config, uint8_t chunkBytes)
{
	I2CTransfer* previous = loadShared(classToUse);
	if (previous)
		previous->end();
	port = &wire;
	chunkSize = chunkBytes ? chunkBytes : 1;
	interByteTimeout = config.timeout ? config.timeout : UINT32_MAX;
	configST parserConfig = config;
	if (parserConfig.debugPort == static_cast<Stream*>(port))
		parserConfig.debugPort = &Serial;
	// Wire records arrival gaps in the queue. Parsing time in loop() can
	// be arbitrarily later than the actual arrival of a transaction.
	parserConfig.timeout = UINT32_MAX;
	packet.begin(parserConfig);
	head = tail = 0;
	lastArrival = 0;
	overflow = false;
	lostInput = false;
	bytesRead = 0;
	status = NO_DATA;
	transmissionStatus = 0;
	storeShared(classToUse, this);
	port->onReceive(processData);
}

void I2CTransfer::begin(TwoWire& wire, const bool& debug, Stream& debugPort, uint8_t chunkBytes)
{
	configST config;
	config.debug = debug;
	config.debugPort = &debugPort;
	config.timeout = DEFAULT_TIMEOUT;
	begin(wire, config, chunkBytes);
}

uint8_t I2CTransfer::sendData(const uint16_t& messageLen, const uint8_t& packetID, const uint8_t& targetAddress)
{
#if SERIALTRANSFER_TX_CAPACITY < 255
	if (messageLen > SERIALTRANSFER_TX_CAPACITY)
	{
		transmissionStatus = 0xFF;
		return 0;
	}
#endif
	if (!port || targetAddress > 0x7F)
	{
		transmissionStatus = 4;
		return 0;
	}

	const uint8_t length = packet.constructPacket(messageLen, packetID);
	const uint16_t frameSize = PREAMBLE_SIZE + (uint16_t)length + POSTAMBLE_SIZE;
	uint16_t offset = 0;
	transmissionStatus = 0;
	while (offset < frameSize)
	{
		port->beginTransmission(targetAddress);
		const uint16_t remaining = frameSize - offset;
		const uint16_t end = offset + (remaining < chunkSize ? remaining : chunkSize);
		while (offset < end)
		{
			uint8_t value;
			if (offset < PREAMBLE_SIZE)
				value = packet.preamble[offset];
			else if (offset < PREAMBLE_SIZE + (uint16_t)length)
				value = packet.txBuff[offset - PREAMBLE_SIZE];
			else
				value = packet.postamble[0];
			// Some Wire cores always return the requested length from the
			// bulk overload, even when their fixed buffer filled early.
			if (port->write(value) != 1)
				break;
			++offset;
		}
		transmissionStatus = port->endTransmission();
		if (!transmissionStatus && offset < end)
			transmissionStatus = 0xFF;
		if (transmissionStatus)
			return 0;
	}
	return length;
}

void I2CTransfer::processData(int count)
{
#ifdef __AVR__
	I2CTransfer* transfer = loadShared(classToUse);
#else
	ReceiveScope receiveScope;
	I2CTransfer* transfer = __atomic_load_n(&classToUse, __ATOMIC_SEQ_CST);
#endif
	if (!transfer || !transfer->port || count <= 0)
		return;
	TwoWire& wire = *transfer->port;
	uint16_t writePos = loadShared(transfer->head);
	const uint16_t readPos = loadShared(transfer->tail);
	const uint16_t used = writePos >= readPos ? writePos - readPos : RX_CAPACITY - readPos + writePos;
	if ((unsigned int)count > RX_CAPACITY - 1u - used)
	{
		transfer->lostInput = true;
		storeShared(transfer->overflow, true);
		while (count-- > 0 && wire.available() > 0)
			wire.read();
		return;
	}

	const uint32_t now = millis();
	bool gap = transfer->lostInput || (transfer->interByteTimeout != UINT32_MAX
		&& (uint32_t)(now - loadShared(transfer->lastArrival)) >= transfer->interByteTimeout);
	for (int remaining = count; remaining > 0; --remaining)
	{
		const int value = wire.available() > 0 ? wire.read() : -1;
		if (value < 0)
		{
			// The uncommitted bytes are still beyond head. Publish none of
			// them and break continuity before the next transaction.
			transfer->lostInput = true;
			storeShared(transfer->overflow, true);
			return;
		}
		const uint8_t mask = (uint8_t)(1u << (writePos % 8));
		uint8_t& flags = transfer->boundaries[writePos / 8];
		const uint8_t oldFlags = loadShared(flags);
		storeShared(flags, (uint8_t)(gap ? oldFlags | mask : oldFlags & ~mask));
		transfer->input[writePos] = (uint8_t)value;
		if (++writePos == RX_CAPACITY)
			writePos = 0;
		gap = false;
	}
	transfer->lostInput = false;
	storeShared(transfer->lastArrival, now);
	storeShared(transfer->head, writePos);
}

uint8_t I2CTransfer::available()
{
	bytesRead = packet.bytesRead = 0;
	int8_t lastError = NO_DATA;
	uint16_t pos = loadShared(tail);
	const uint16_t limit = loadShared(head);
	status = NO_DATA;
	while (pos != limit)
	{
		if ((loadShared(boundaries[pos / 8]) & (1u << (pos % 8))) && packet.state != Packet::find_start_byte)
		{
			packet.resetParserState();
			lastError = STALE_PACKET_ERROR;
		}
		const uint8_t value = input[pos];
		if (++pos == RX_CAPACITY)
			pos = 0;
		bytesRead = packet.parseAt(value, true, false, 0);
		status = packet.status;
		if (status == NEW_DATA)
		{
			storeShared(tail, pos);
			packet.dispatchCallback();
			return bytesRead;
		}
		if (status <= CRC_ERROR)
			lastError = status;
	}
	storeShared(tail, pos);
	const uint32_t arrival = loadShared(lastArrival);
	if (packet.state != Packet::find_start_byte && interByteTimeout != UINT32_MAX
		&& (uint32_t)(millis() - arrival) >= interByteTimeout && loadShared(head) == pos)
	{
		packet.resetParserState();
		lastError = STALE_PACKET_ERROR;
	}
	bool droppedTransaction;
#ifdef __AVR__
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { droppedTransaction = overflow; overflow = false; }
#else
	droppedTransaction = __atomic_exchange_n(&overflow, false, __ATOMIC_ACQ_REL);
#endif
	if (droppedTransaction)
		lastError = PAYLOAD_ERROR;
	if (lastError <= CRC_ERROR)
	{
		status = lastError;
		if (packet.debug && lastError == STALE_PACKET_ERROR)
			packet.debugPort->println(F("ERROR: STALE PACKET"));
		if (packet.debug && droppedTransaction)
			packet.debugPort->println(F("ERROR: I2C RECEIVE TRANSACTION DROPPED"));
	}
	packet.status = status;
	return 0;
}

bool I2CTransfer::tick()
{
	available();
	return status == NEW_DATA;
}

uint8_t I2CTransfer::currentPacketID()
{
	return packet.currentPacketID();
}

void I2CTransfer::reset()
{
	storeShared(tail, loadShared(head));
	storeShared(overflow, false);
	packet.reset();
	bytesRead = 0;
	status = NO_DATA;
	transmissionStatus = 0;
}
