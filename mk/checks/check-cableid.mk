CHECKS += check-cableid
#| each handheld's own address, MACs and name on its USB cable (src/cableid.c): one serial always
#| the same, two serials (sixteen of one batch too) two of each, every block a /30 in 10.42.2-255;
#| all of it from SHA-256 (FIPS 180-4's vectors) of a fixed prefix and the serial, none of the
#| serial's own digits in the name;
#| with no serial one random value kept on the card and in /run, two at once keeping one; and the
#| boot helper (tools/cableid.c) saying what the launcher says
