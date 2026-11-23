#include "SerialTransfer.h"


SerialTransfer myTransfer;

static const uint16_t FILE_BUFFER_SIZE = 4096;
static const uint8_t FILE_NAME_BUFFER_SIZE = 32;

uint8_t receivedFile[FILE_BUFFER_SIZE];
char fileName[FILE_NAME_BUFFER_SIZE];
uint16_t fileSize = 0;
uint16_t nextOffset = 0;
uint32_t expectedHash = 0;
uint32_t runningHash = 2166136261UL;
bool fileActive = false;
bool fileFailed = false;


uint16_t get16(const uint8_t* in)
{
	return (uint16_t)in[0] | ((uint16_t)in[1] << 8);
}


uint32_t get32(const uint8_t* in)
{
	return (uint32_t)in[0]
		| ((uint32_t)in[1] << 8)
		| ((uint32_t)in[2] << 16)
		| ((uint32_t)in[3] << 24);
}


void printReceivedFile()
{
	Serial.println();
	Serial.print(F("Received file: "));
	Serial.println(fileName);
	Serial.print(F("Bytes: "));
	Serial.println(fileSize);
	Serial.print(F("FNV-1a checksum: 0x"));
	Serial.println(runningHash, HEX);
	Serial.println(F("--- file contents ---"));
	Serial.write(receivedFile, fileSize);
	Serial.println();
	Serial.println(F("--- end of file ---"));
}


void processPacket()
{
	const uint8_t packetID = myTransfer.currentPacketID();
	const uint8_t payloadLength = myTransfer.bytesRead;
	const uint8_t* data = myTransfer.packet.rxBuff;

	if (packetID == 0)
	{
		if (payloadLength < 7)
			return;

		const uint16_t requestedSize = get16(data);
		const uint8_t nameLength = payloadLength - 6;
		if (requestedSize > FILE_BUFFER_SIZE || nameLength == 0
			|| nameLength >= FILE_NAME_BUFFER_SIZE)
		{
			Serial.println(F("Rejected file header: size or name is too large."));
			fileActive = false;
			return;
		}

		fileSize = requestedSize;
		expectedHash = get32(data + 2);
		memcpy(fileName, data + 6, nameLength);
		fileName[nameLength] = '\0';
		nextOffset = 0;
		runningHash = 2166136261UL;
		fileFailed = false;
		fileActive = true;
		Serial.print(F("Receiving "));
		Serial.print(fileName);
		Serial.print(F(" ("));
		Serial.print(fileSize);
		Serial.println(F(" bytes)."));
		return;
	}

	if (!fileActive)
		return;

	if (packetID == 1)
	{
		if (payloadLength <= 2)
		{
			fileFailed = true;
			return;
		}

		const uint16_t offset = get16(data);
		const uint16_t chunkLength = payloadLength - 2;
		if (offset != nextOffset || (uint32_t)offset + chunkLength > fileSize)
		{
			fileFailed = true;
			Serial.println(F("File chunk missing, repeated, or out of order."));
			return;
		}

		for (uint16_t i = 0; i < chunkLength; ++i)
		{
			receivedFile[offset + i] = data[2 + i];
			runningHash = (runningHash ^ data[2 + i]) * 16777619UL;
		}
		nextOffset += chunkLength;
		return;
	}

	if (packetID == 2)
	{
		if (payloadLength != 6)
			fileFailed = true;
		else
		{
			const uint16_t claimedSize = get16(data);
			const uint32_t claimedHash = get32(data + 2);
			if (claimedSize != fileSize || claimedHash != expectedHash
				|| nextOffset != fileSize || runningHash != expectedHash)
				fileFailed = true;
		}

		if (fileFailed)
			Serial.println(F("File transfer failed validation; send the file again."));
		else
			printReceivedFile();
		fileActive = false;
	}
}


void setup()
{
	Serial.begin(115200);
	Serial1.begin(115200);
	myTransfer.begin(Serial1);
	Serial.println(F("UART file-transfer receiver ready."));
}


void loop()
{
	myTransfer.available();
	if (myTransfer.status == NEW_DATA)
		processPacket();
}
