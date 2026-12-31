#pragma once
#include "Arduino.h"
#if defined(__AVR__)
#include <avr/pgmspace.h>
#endif


/** @brief CRC-8 with a flash lookup table for the standard polynomial. */
class PacketCRC
{
  public: // <<---------------------------------------//public
	/** @brief Table polynomial (default 0x9B); call generateTable() after changing it. */
	uint8_t poly = 0;


	/**
	 * @brief Construct a CRC lookup table.
	 * @param polynomial CRC polynomial; defaults to 0x9B.
	 * @param Retained width argument for source compatibility. The width is always 8 bits.
	 */
	constexpr PacketCRC(const uint8_t& polynomial = 0x9B, const uint8_t& = 8)
		: poly(polynomial), activePolynomial(polynomial)
	{}

	/** @brief Apply the configured polynomial. Custom polynomials are computed without a table. */
	void generateTable()
	{
		activePolynomial = poly;
	}

	/** @brief Print the lookup table to the global Serial stream for diagnostics. */
	void printTable()
	{
		printTable(Serial);
	}

	/** @brief Print the lookup table to the supplied stream for diagnostics. */
	void printTable(Stream& output)
	{
		for (uint16_t i = 0; i < 256; i++)
		{
			output.print(calculate((uint8_t)i), HEX);

			if ((i + 1) % 16)
				output.print(' ');
			else
				output.println();
		}
	}

	/** @brief Return the table entry for a byte value. */
	uint8_t calculate(const uint8_t& val)
	{
		return update(0, val);
	}

	/**
	 * @brief Update an existing CRC with one byte.
	 * @param current Current CRC accumulator.
	 * @param val Next input byte.
	 * @return Updated CRC accumulator.
	 */
	inline uint8_t update(const uint8_t current, const uint8_t val)
	{
		const uint8_t index = current ^ val;
		if (activePolynomial != 0x9B)
			return calculateCustom(index, activePolynomial);
#if defined(__AVR__)
		return pgm_read_byte(defaultTable + index);
#else
		return defaultTable[index];
#endif
	}

	/**
	 * @brief Calculate CRC-8 over a byte array, starting with accumulator zero.
	 * @param arr Input bytes.
	 * @param len Number of bytes to process.
	 * @return Calculated CRC.
	 */
	uint8_t calculate(const uint8_t* arr, const uint16_t len)
	{
		uint8_t crc = 0;
		for (uint16_t i = 0; i < len; i++)
			crc = update(crc, arr[i]);

		return crc;
	}


  private: // <<---------------------------------------//private
	uint8_t activePolynomial;
	static const uint8_t defaultTable[256];
	static uint8_t calculateCustom(uint8_t value, uint8_t polynomial);
};


/** @brief Shared CRC-8 lookup table used by packet construction and parsing. */
extern PacketCRC crc;
