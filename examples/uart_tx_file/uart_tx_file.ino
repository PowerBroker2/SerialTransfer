#include "SerialTransfer.h"


SerialTransfer myTransfer;

const char file[] = "Lorem ipsum dolor sit amet, consectetuer adipiscing elit. Aenean commodo ligula eget dolor. Aenean massa. Cum sociis natoque penatibus et magnis dis parturient montes, nascetur ridiculus mus. Donec quam felis, ultricies nec, pellentesque eu, pretium quis, sem. Nulla consequat massa quis enim. Donec pede justo, fringilla vel, aliquet nec, vulputate eget, arcu. In enim justo, rhoncus ut, imperdiet a, venenatis vitae, justo. Nullam dictum felis eu pede mollis pretium. Integer tincidunt. Cras dapibus. Vivamus elementum semper nisi. Aenean vulputate eleifend tellus. Aenean leo ligula, porttitor eu, consequat vitae, eleifend ac, enim. Aliquam lorem ante, dapibus in, viverra quis, feugiat a, tellus. Phasellus viverra nulla ut metus varius laoreet. Quisque rutrum. Aenean imperdiet. Etiam ultricies nisi vel augue. Curabitur ullamcorper ultricies nisi. Nam eget dui. Etiam rhoncus. Maecenas tempus, tellus eget condimentum rhoncus, sem quam semper libero, sit amet adipiscing sem neque sed ipsum. Nam quam nunc, blandit vel, luctus pulvinar, hendrerit id, lorem. Maecenas nec odio et ante tincidunt tempus. Donec vitae sapien ut libero venenatis faucibus. Nullam quis ante. Etiam sit amet orci eget eros faucibus tincidunt. Duis leo. Sed fringilla mauris sit amet nibh. Donec sodales sagittis magna. Sed consequat, leo eget bibendum sodales, augue velit cursus nunc, quis gravida magna mi a libero. Fusce vulputate eleifend sapien. Vestibulum purus quam, scelerisque ut, mollis sed, nonummy id, metus. Nullam accumsan lorem in dui. Cras ultricies mi eu turpis hendrerit fringilla. Vestibulum ante ipsum primis in faucibus orci luctus et ultrices posuere cubilia Curae; In ac dui quis mi consectetuer lacinia. Nam pretium turpis et arcu. Duis arcu tortor, suscipit eget, imperdiet nec, imperdiet iaculis, ipsum. Sed aliquam ultrices mauris. Integer ante arcu, accumsan a, consectetuer eget, posuere ut, mauris. Praesent adipiscing. Phasellus ullamcorper ipsum rutrum nunc. Nunc nonummy metus. Vestib";
const uint16_t fileSize = sizeof(file) - 1;
char fileName[] = "test.txt";


void setup()
{
  Serial.begin(115200);
  Serial1.begin(115200);
  
  myTransfer.begin(Serial1);
}


uint32_t calculateFileHash()
{
	uint32_t hash = 2166136261UL;
	for (uint16_t i = 0; i < fileSize; ++i)
		hash = (hash ^ (uint8_t)file[i]) * 16777619UL;
	return hash;
}


void put16(uint8_t* out, const uint16_t value)
{
	out[0] = (uint8_t)value;
	out[1] = (uint8_t)(value >> 8);
}


void put32(uint8_t* out, const uint32_t value)
{
	for (uint8_t i = 0; i < 4; ++i)
		out[i] = (uint8_t)(value >> (8u * i));
}


bool sendPacket(const uint8_t packetID, const uint16_t payloadLength)
{
	const uint8_t sent = myTransfer.sendData(payloadLength, packetID);
	if (sent == payloadLength && myTransfer.transmissionStatus == 0)
		return true;

	Serial.print(F("UART write failed for packet ID "));
	Serial.println(packetID);
	// Allow the receiver to discard a partially written frame before the next file attempt.
	delay(60);
	return false;
}


bool sendFile()
{
	const uint32_t hash = calculateFileHash();
	const uint8_t fileNameLength = sizeof(fileName) - 1;
	put16(myTransfer.packet.txBuff, fileSize);
	put32(myTransfer.packet.txBuff + 2, hash);
	memcpy(myTransfer.packet.txBuff + 6, fileName, fileNameLength);
	if (!sendPacket(0, 6 + fileNameLength))
		return false;

	for (uint16_t offset = 0; offset < fileSize;)
	{
		const uint16_t remaining = fileSize - offset;
		const uint8_t chunkLength = (remaining > MAX_PACKET_SIZE - 2)
			? MAX_PACKET_SIZE - 2 : (uint8_t)remaining;
		put16(myTransfer.packet.txBuff, offset);
		for (uint16_t i = 0; i < chunkLength; ++i)
			myTransfer.packet.txBuff[2 + i] = (uint8_t)file[offset + i];
		if (!sendPacket(1, 2 + chunkLength))
			return false;
		offset += chunkLength;
		delay(100);
	}

	put16(myTransfer.packet.txBuff, fileSize);
	put32(myTransfer.packet.txBuff + 2, hash);
	return sendPacket(2, 6);
}


void loop()
{
	if (sendFile())
		Serial.println(F("File transfer sent; receiver will verify its size and checksum."));
	delay(10000);
}
