# The wave table in the VS firmware (firmware v1.1)

The VS main firmware is two 32 KB EPROMs (MSB = even bytes, LSB = odd bytes of the 68000's 64 KB image). In the
interleaved image the ROM waves are 95 records of 192 bytes from 0xB8C0 to the end (95 x 192 = 0x4740):

* bytes 0-127: the high 8 bits of samples 0-127 (signed, in order)
* bytes 128-191: the low 4 bits, two samples per byte: high nibble = even sample, low nibble = odd sample

Sample = high * 16 + low nibble (12-bit two's complement). Checks: record 0 decodes to a cosine within 0.31 LSB rms
(the nibble order and the alternatives all give >= 4.7); record 94 (VS wave 126) is the blank wave; square-wave
records show their low nibbles as runs of F/0/1 matching the high bytes. These are VS waves 32-126 = waves 1-95 of the
original instrument, as its manual says.

Revolver finds the table by the first record's opening bytes (7F 7F 7F 7E 7D 7C 7A 78) and checks the cosine's
midpoint, so another firmware revision with the table elsewhere still imports. Nothing from the firmware ships with
Revolver; import reads the user's copy on the MPC.
