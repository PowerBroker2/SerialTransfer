#include "SerialTransfer.h"


/*
 void SerialTransfer::begin(Stream &_port, configST configs)
 Description:
 ------------
  * Advanced initializer for the SerialTransfer Class
 Inputs:
 -------
  * const Stream &_port - Serial port to communicate over
  * const configST configs - Struct that holds config
  values for all possible initialization parameters
 Return:
 -------
  * void
*/
void SerialTransfer::begin(Stream& _port, const configST configs)
{
	port = &_port;
	configST parserConfigs = configs;
	if (!parserConfigs.debugPort)
		parserConfigs.debugPort = &Serial;
	if (parserConfigs.debugPort == port)
	{
		if (&Serial != port)
			parserConfigs.debugPort = &Serial;
		else
			parserConfigs.debug = false;
	}
	packet.begin(parserConfigs);
	bytesRead = 0;
	status = NO_DATA;
	transmissionStatus = 0;
}


/*
 void SerialTransfer::begin(Stream &_port, const bool _debug, Stream &_debugPort)
 Description:
 ------------
  * Simple initializer for the SerialTransfer Class
 Inputs:
 -------
  * const Stream &_port - Serial port to communicate over
  * const bool _debug - Whether or not to print error messages
  * const Stream &_debugPort - Serial port to print error messages
 Return:
 -------
  * void
*/
void SerialTransfer::begin(Stream& _port, const bool _debug, Stream& _debugPort, uint32_t _timeout)
{
	port = &_port;
	Stream* diagnostics = &_debugPort;
	bool debugEnabled = _debug;
	if (diagnostics == port)
	{
		if (&Serial != port)
			diagnostics = &Serial;
		else
			debugEnabled = false;
	}
	packet.begin(debugEnabled, *diagnostics, _timeout);
	bytesRead = 0;
	status = NO_DATA;
	transmissionStatus = 0;
}


bool SerialTransfer::writeAll(const uint8_t* data, size_t length)
{
	size_t written = 0;
	while (written < length)
	{
		const size_t count = port->write(data + written, length - written);
		if (!count || count > length - written)
			return false;
		written += count;
	}
	return true;
}


/*
 uint8_t SerialTransfer::sendData(const uint16_t &messageLen, const uint8_t packetID)
 Description:
 ------------
  * Send a specified number of bytes in packetized form
 Inputs:
 -------
  * const uint16_t &messageLen - Number of values in txBuff
  to send as the payload in the next packet
  * const uint8_t packetID - The packet 8-bit identifier
 Return:
 -------
  * uint8_t numBytesIncl - Number of payload bytes included in packet
*/
uint8_t SerialTransfer::sendData(const uint16_t& messageLen, const uint8_t packetID)
{
	if (!port
#if SERIALTRANSFER_TX_CAPACITY < 255
		|| messageLen > SERIALTRANSFER_TX_CAPACITY
#endif
	)
	{
		transmissionStatus = 0xFF;
		return 0;
	}

	const uint8_t payloadLen = packet.constructPacket(messageLen, packetID);
	transmissionStatus = 0;
	if (!writeAll(packet.preamble, PREAMBLE_SIZE)
		|| !writeAll(packet.txBuff, payloadLen)
		|| !writeAll(packet.postamble, POSTAMBLE_SIZE))
	{
		transmissionStatus = 0xFF;
		return 0;
	}

	return payloadLen;
}


/*
 uint8_t SerialTransfer::available()
 Description:
 ------------
  * Parses incoming serial data, analyzes packet contents,
  and reports errors/successful packet reception
 Inputs:
 -------
  * void
 Return:
 -------
  * uint8_t bytesRead - Num bytes in RX buffer
*/
uint8_t SerialTransfer::available()
{
	bytesRead = 0;
	if (!port)
	{
		status = NO_DATA;
		return 0;
	}

	int8_t lastError = CONTINUE;
	const int buffered = port->available();

	if (buffered <= 0)
	{
		packet.parse(0, false);
		status = packet.status;
		return 0;
	}

	// The Stream has no arrival timestamps for these already buffered bytes.
	// Use one observation time for the batch and avoid a clock read per byte.
	const uint32_t now = packet.timeoutEnabled() ? millis() : 0;
	for (int remaining = buffered; remaining > 0; --remaining)
	{
		const int recChar = port->read();
		if (recChar < 0)
		{
			packet.parse(0, false);
			status = packet.status;
			break;
		}

		bytesRead = packet.parseAt((uint8_t)recChar, true, false, now);
		status = packet.status;

		if (status == NEW_DATA)
		{
			packet.dispatchCallback();
			return bytesRead;
		}

		if (status <= CRC_ERROR)
			lastError = status;
	}

	if (lastError != CONTINUE)
		status = lastError;

	return bytesRead;
}


/*
 bool SerialTransfer::tick()
 Description:
 ------------
  * Checks to see if any packets have been fully parsed. This
  is basically a wrapper around the method "available()" and
  is used primarily in conjunction with callbacks
 Inputs:
 -------
  * void
 Return:
 -------
  * bool - Whether or not a full packet has been parsed
*/
bool SerialTransfer::tick()
{
	available();
	return status == NEW_DATA;
}


/*
 uint8_t SerialTransfer::currentPacketID()
 Description:
 ------------
  * Returns the ID of the last parsed packet
 Inputs:
 -------
  * void
 Return:
 -------
  * uint8_t - ID of the last parsed packet
*/
uint8_t SerialTransfer::currentPacketID()
{
	return packet.currentPacketID();
}


/*
 void SerialTransfer::reset()
 Description:
 ------------
  * Clears out the tx, and rx buffers, plus resets
  the "bytes read" variable, finite state machine, etc
 Inputs:
 -------
  * void
 Return:
 -------
  * void
*/
void SerialTransfer::reset()
{
	const int buffered = port ? port->available() : 0;
	for (int remaining = buffered; remaining > 0; --remaining)
	{
		if (port->read() < 0)
			break;
	}

	packet.reset();
	bytesRead = 0;
	status = NO_DATA;
	transmissionStatus = 0;
}
