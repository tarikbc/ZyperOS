CHECKS += check-cableid
#| each handheld's own address, MACs and name on its USB cable (src/cableid.c): one serial always
#| the same for every handheld in config/handhelds, two serials (sixteen of one batch too) two of
#| each, every block a /30 in 10.42.2-255; all of it from SHA-256 (FIPS 180-4's vectors) of a fixed
#| prefix and the serial, none of the serial's own digits in the name;
#| with no serial one random value kept on the card and in /run, two at once keeping one; the
#| built-in Wi-Fi's MAC address from the same value (the TrimUI handhelds' XR829), one serial one
#| address, two serials two, sixteen of one batch sixteen with sixteen last two bytes (the Link Cable
#| host's name), unicast and locally administered, from SHA-256 of its own prefix and the serial;
#| and the boot helper (tools/cableid.c) saying what the launcher says
