# Light link

An NXP FRDM-MCXN236 sends text to an ESP32-CAM using only the flicker of its on-board red LED. No wire, Wi-Fi or Bluetooth carries the message.

The LED changes in 1 ms slots, too fast to see. The camera captures a picture row by row, so the flicker shows up as bright and dark bands. The ESP32-CAM turns the bands back into text by itself.

This technique is called optical camera communication and is an existing research field. This is a small working version on two low-cost boards.

## Packet format

Each letter is one 38 ms packet:

| Start marker | Position | Letter | Error check |
| --- | --- | --- | --- |
| 6 slots | 4 bits | 7 bits | 5 bits (CRC-5) |

- Every bit is one on slot and one off slot (Manchester coding).
- Two extra packets carry the message length and a 7-bit check on the whole message.
- The camera catches packets in any order and rebuilds the message by position.

The shared definition is `light_packet.h`. The copies in `light_tx` and `light_rx` must stay identical.

## Measured results

Dark room, camera 1-2 cm above the LED, thin white paper as a diffuser:

| Measurement | Result |
| --- | --- |
| Band width at 500 Hz and 250 Hz flicker | 6.89 and 13.82 rows |
| Live single letters | 79 received, 0 wrong |
| `HELLO`, 8 words | 3.6 s on average (1.1 to 5.6 s), 0 wrong |
| 10-letter word, one run | 13.8 s |
| Decode time on the ESP32-CAM | about 27 ms per picture |

These are unedited pictures from the ESP32-CAM. Halving the flicker rate doubles the band width:

![Two camera pictures: thin bright bands on the left, bands twice as wide on the right](images/bands_500hz_250hz.png)

*Left: LED at 500 Hz. Right: LED at 250 Hz.*

Different letters make different band patterns. Both of these decode correctly:

![Two camera pictures with different patterns of thick and thin bright bands](images/letters_a_k.png)

*Left: `A`. Right: `K`. Taken with the earlier single-letter packet format, which `tools/decode_light.py` reads.*

`tests/link_sim.cpp` runs the real receiver code against simulated pictures. In 4,500 simulated messages it produced no wrong words; 22 did not arrive within 60 simulated seconds.

## Known limits

- Some long words are slow, because the repeat cycle can fall into step with the camera's picture rate.
- Alignment is sensitive. Range, room light and top speed have not been measured.
- Messages are one way, up to 14 characters, and fixed in the code.
- `tools/decode_light.py` reads only the earlier single-letter format.

## Folders

| Path | What it is |
| --- | --- |
| `light_tx` | NXP sender. The message is `TX_MESSAGE` in `light_tx.c` |
| `light_rx` | ESP32-CAM receiver |
| `stripe_test` | First test: counts flicker bands in a picture |
| `tests` | Simulation test that runs on a PC |
| `tools` | Live viewer and camera photo tool (need `pyserial` and `Pillow`) |

## Build and run

**Sender** (MCUXpresso SDK 26.12, from the SDK folder):

```sh
west build -b frdmmcxn236 <path>/light_tx --toolchain armgcc --config debug -d build/light_tx
LinkServer flash MCXN236:FRDM-MCXN236 load build/light_tx/light_tx.elf
```

**Receiver** (Arduino ESP32 package 4.0.0): open `light_rx/light_rx.ino`, choose **AI Thinker ESP32-CAM** and upload.

**Watch it:** `python tools/watch.py COM17`, using your camera's port. Move the lens slowly over the LED until letters appear.
