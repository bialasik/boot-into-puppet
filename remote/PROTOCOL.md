# Remote control protocol

The agent `PUPPET.COM` ([src/remote/puppet.asm](../src/remote/puppet.asm)) listens on UDP port 19930 at the same IP address as the mTCP programs. The client is [puppet.py](puppet.py), and [mcp_server.py](mcp_server.py) makes it available to Claude.

## How the agent shares the card

The agent registers with the packet driver as the receiver of IP and ARP, then takes over INT 60h and acts as a packet driver itself. It keeps the packets for its own port and hands the rest to whichever program has registered with it. It answers ARP itself, so the computer is reachable even when no network program is running.

There are two kinds of operation:

- **fast** (screen, keys, memory, ports, restart): executed right after the packet arrives, once the card driver has finished. They also work when a program hangs, as long as interrupts are on.
- **INTR** (DOS and BIOS): waits for a safe moment: InDOS = 0 or INT 28h, no critical error, no disk operation and no other hardware interrupt in progress.

## Packet

Numbers are little-endian.

| Offset | Field | Description |
|---|---|---|
| 0 | `PUP2` | marker |
| 4 | session, 4 | different after every load of the agent; zero in HELLO |
| 8 | number, 4 | grows with every operation |
| 12 | operation, 1 | bit 7 is set in replies |
| 13 | status, 1 | 0 ok, 1 in progress, 2 busy with another operation, 3 rejected, 4 open the session again (HELLO) |
| 14 | data length, 2 | |
| 16 | data | at most 1126 bytes |

Damage is detected by the ordinary UDP checksum. The agent computes it in replies and verifies it in requests (zero means the sender did not compute one). A packet with a wrong checksum is dropped without a reply.

An operation is executed when its number is higher than the last one. Otherwise the agent looks at the sender (address and port):

- **the same as last time:** an equal number is a repeat after a lost reply, so the agent sends the result again without executing the operation twice. A lower number is dropped.
- **a different one:** somebody else was in control in the meantime. The agent replies with status 4, and the client asks for the current number with HELLO and sends the operation with a new one.

| No. | Operation | Data |
|---|---|---|
| 0 | HELLO | 8 random bytes, returned in the reply together with the agent's description; may be a broadcast |
| 1 | PEEK | segment, offset, length, step (1), VGA plane (1, FFh = none) |
| 2 | POKE | segment, offset, bytes |
| 3 | PORT | size 1/2/4 (+80h to write), port, value (4) |
| 4 | KEYS | words for the BIOS keyboard buffer; result: how many fitted |
| 5 | SCAN | raw codes through the keyboard controller |
| 6 | STAT | INT 28h counter, clock, InDOS, critical error, INT 13h, INTR state, current PSP |
| 7 | INDEX | index port, first register, count (VGA registers) |
| 8 | BOOT | 0 quick restart, 1 full |
| 9 | CANCEL | give up a waiting INTR |
| 10 | INTR | interrupt number, 0, where the result is (segment, offset, length), registers AX BX CX DX SI DI BP DS ES, data |

Segment FFFFh means the agent's segment. INTR rejects DOS functions 00-0Ch, 31h, 4Bh and 4Ch, because calling them from the agent would damage the running program.

## Who can take control

There is no password: **anyone on the internal network is in control**. The agent accepts packets only from private addresses (10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, 169.254.0.0/16) and drops the rest without a reply. The contents are not encrypted. Use it only on a network you trust and do not forward the port from the internet: a router that replaces the sender's address with its own would bypass this check.
