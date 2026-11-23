# SerialTransfer examples

For a computer and one board connected by USB, start with the [USB echo sketch](../README.md#quick-start-echo-a-packet-over-usb). For one board with a spare hardware UART, try `Serial_MinimalLoopback`. For two I²C boards, start with `I2C_MinimalTwoBoard`. The table below lists the wiring for each sketch.

## Serial

| Example | What it demonstrates | Setup |
| --- | --- | --- |
| [Serial_MinimalLoopback](Serial_MinimalLoopback/Serial_MinimalLoopback.ino) | Sends a counter and verifies its echo. | Uses `Serial1` with a TX1-to-RX1 jumper when available. Otherwise it uses `SoftwareSerial` at 9600 baud; upload the same sketch to a second board with `SERIALTRANSFER_SOFTWARE_SERIAL_PEER` set to `1`, cross-connect TX/RX, and share ground. |
| [Serial_Callbacks](Serial_Callbacks/Serial_Callbacks.ino) | Dispatches different callbacks by packet ID. | Jumper TX1 to RX1; open the USB Serial monitor at 115200 baud. |
| [Serial_LoopbackStress](Serial_LoopbackStress/Serial_LoopbackStress.ino) | Measures 255-byte packet throughput, verified goodput, latency, and parser errors. | Designed for Teensy 4.x `Serial1` with a TX1-to-RX1 jumper; defaults to 115200 baud and a 10-second run. Other boards need an RX ring buffer large enough to hold the incoming frame while the transmit call completes. |
| [Serial_FileTransferSender](Serial_FileTransferSender/Serial_FileTransferSender.ino) and [Serial_FileTransferReceiver](Serial_FileTransferReceiver/Serial_FileTransferReceiver.ino) | Transfers a 512-byte generated file in acknowledged chunks and verifies the complete-file FNV-1a checksum. | Upload one sketch to each board. Cross-connect TX1/RX1 in both directions and connect grounds. |
| [uart_tx_file](uart_tx_file/uart_tx_file.ino) and [uart_rx_file](uart_rx_file/uart_rx_file.ino) | Demonstrates a one-way text-file transfer with byte offsets and a whole-file checksum. | Upload one sketch to each board and cross-connect Serial1 TX/RX with a shared ground. This minimal example detects missing chunks but does not retry them; use the Serial_FileTransfer pair for acknowledged retries. |

## I²C

I²C uses a master and a slave board; wiring SDA and SCL back to the same board
does not create a useful loopback test.

| Example | What it demonstrates | Setup |
| --- | --- | --- |
| [I2C_MinimalTwoBoard](I2C_MinimalTwoBoard/I2C_MinimalTwoBoard.ino) | Sends a counter from an I²C master to a slave. | Upload to both boards; set `I2C_TEST_MASTER` to `1` on the master and `0` on the slave. Slave address is `0x42`. |
| [I2C_Callbacks](I2C_Callbacks/I2C_Callbacks.ino) | Dispatches callbacks by packet ID from normal loop context. | Same two-board setup and role switch as I2C_MinimalTwoBoard. |
| [I2C_LoopbackStress](I2C_LoopbackStress/I2C_LoopbackStress.ino) | Measures full-size packet round-trip latency, estimated bus rate, verified payload goodput, and parser/sequence errors. | Upload to both boards; set the role macro. The master prints the benchmark, the slave prints receive analysis. Defaults to 100 kHz, 255-byte payloads, and 10 seconds. |
| [I2C_FileTransferMaster](I2C_FileTransferMaster/I2C_FileTransferMaster.ino) and [I2C_FileTransferSlave](I2C_FileTransferSlave/I2C_FileTransferSlave.ino) | Transfers a 512-byte generated file in acknowledged chunks and verifies its complete-file checksum. | Upload one sketch to each board. The slave address is `0x42`; connect SDA, SCL, and ground. |

The I²C file-transfer example uses SerialTransfer frames for file data and a
small master-requested I²C response for chunk acknowledgements. A master must
initiate every I²C read; a slave cannot transmit spontaneously.

## General notes

- Open debug monitors at 115200 baud unless a sketch says otherwise.
- `Serial_MinimalLoopback` selects `SoftwareSerial` when the board core does not expose
  the common `Serial1` feature macros. Set `SERIALTRANSFER_USE_SOFTWARE_SERIAL`
  to `0` or `1` at the top of the sketch to override detection.
- Packet IDs select callback-array entries. Null callback entries are skipped;
  callback arrays can cover IDs 0 through 255.
- I²C frames are split into consecutive transactions of at most 32 bytes by
  default. On a sender with a smaller Wire buffer, pass its capacity as the
  final argument to `begin()`, for example `transfer.begin(Wire, false, Serial, 16)`.
- The acknowledged file-transfer sketches generate a deterministic 512-byte test file in
  code, so they need no SD card. Replace the sample byte source with a storage
  read when adapting them to a real file.
- `SPITransfer` is unavailable in the current library source. The old SPI file
  sketches are retained under [Legacy](Legacy/) for reference; use the Serial
  or I²C file-transfer examples for supported transports.
- The old flat sketches are preserved under [Legacy](Legacy/). Use the curated
  sketches above for the current packet format.
