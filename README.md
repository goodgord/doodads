# Doodads

Doodads is a song-writing instrument for the M-VAVE FM-1, laid out like Korg Gadget. Instruments ("doodads") run left to
right. Scenes such as verse and chorus run top to bottom. Each doodad has one clip in each scene, and each clip has its own
length.

It runs in a browser. It also runs on a real FM-1, where version 0.2 has played five busy tracks
without glitches. That version is still being tested.

- [What it is, with pictures](https://goodgord.github.io/doodads/)
- [Play it in a browser](https://goodgord.github.io/doodads/play/)
- [Install it on an FM-1](https://goodgord.github.io/doodads/install/), using Chrome or Edge and a USB cable
- [Read the manual](https://goodgord.github.io/doodads/manual/)

![The ten doodads' faceplates](docs/faceplates.png)

![Songs on the shelf](docs/songs.png)

## Try it

Play it at <https://goodgord.github.io/doodads/play/>. To run it on your own computer instead, read on.

On a Mac, with clang, Python 3 and Rust installed:

```bash
./build.sh play
```

Open <http://localhost:8137/play/> and click the screen. The page lists the keys. Your songs are saved in the
browser as you work. The buttons under the instrument save them to files and open them again, which is how to move songs to
another browser or computer. Only one tab can have Doodads open at a time.

## The doodads

A new song starts with the first four. A song holds up to eight, with at most two Thumpers and two Squelchers.

| Doodad | Sound | LOOM-8 engine |
| --- | --- | --- |
| Thumper | drum kit, 11 sounds on the white keys | kit |
| Squelcher | acid bass, one note at a time | acid |
| Tinkler | FM keys and bells | rayon |
| Stacker | analogue-style chords and leads | knit |
| Sweeper | wavetables that change shape | jacquard |
| Swirler | organ with a rotary speaker | bellows |
| Twanger | plucked, bowed and blown models | cane |
| Clanger | metal, glass and wood | lace |
| Crooner | voices | voile |
| Fistful | a chord from every key | tartan |

## How songs work

- A scene lasts as long as its longest clip that has notes. Shorter clips loop under it.
- Zoomed in on a clip, PLAY loops its scene, with all its doodads. On the HOME page, PLAY goes from the chosen scene to
  the end of the song, then starts again from the first scene until you press PLAY. Zooming in or out while playing switches between the two.
- REC counts four beats, then loops the scene and adds what you play. It clicks on each beat until the scene has drums.
- Turning down past the last scene asks about a new one. SEL copies a scene, and KNOB 1 picks which. SEQ starts an empty
  one. Nothing is made until one of them is pressed. This works zoomed in and
  on the HOME page. There, SEL also copies any scene to the end.
- On the HOME page, SEQ clears the highlighted clip. On an empty clip, SEQ twice removes the whole scene. ARP brings either
  back.
- On the HOME page, KNOB 4 moves the highlighted scene up or down the song.
- EDIT on the HOME page opens the mixer. ALGORITHM chooses a doodad, and the four knobs set its level, pan, echo and
  reverb. SEL mutes it and SEQ solos it. More than one can be soloed. Mutes are saved with the song, and solos are not.
- GLO shows all your songs as cassettes on a shelf. SELECT chooses one, SEL opens it, PLAY plays it, SAVE copies it, and SEQ
  twice removes it. ARP brings back the last one removed. KNOBS 1 and 2 change the two words of its title, and KNOB 3 its
  colour. KNOB 4 sets whether the song loops or stops at its end. The empty tape at the end starts a new song. The shelf holds 32 songs, or
  fewer if they are very large: it keeps to the 288 KB an FM-1 has room for. The demo song takes 4 KB of that.
- A song is saved a second after each change, and when you open another one. There is no save button to remember.
- SAVE copies one clip: press it on the clip, move to another place, and press it again. SEQ cancels. The copy replaces
  what was there and takes the same length. It works on the HOME page and zoomed in. Drums only copy to drums.
- Turning right past the last doodad opens the chooser. SEL adds the doodad on screen and HOME cancels.
- A tap on SEL opens a doodad, with its sounds and all its knobs. ENV and FX open it at those knobs.
- A slow turn of ALGORITHM goes through a clip's notes, then on to the next doodad. A quick spin skips the notes. The four
  knobs change the highlighted note's pitch, start, length and loudness, and SEQ removes it.
- Zoomed in with no note highlighted, KNOB 1 sets the clip's length, up to 16 bars. The new bars repeat the ones it had, and
  turning back takes them away again. ARP undoes the whole change. KNOB 2 sets the recording's timing and KNOB 3 the level.
  EDIT switches the knobs to the doodad's sound, and back. SEQ twice clears the clip.
- LFO opens the part writer for the clip in view. SEL writes a part, and SEL again writes another. ARP goes back to the last
  one. The knobs set its style, how busy it is and how varied it is. Thumper writes beats, Squelcher writes basslines, and
  the others write tunes, chords, arpeggios or simple basslines. Fistful writes one key for each chord. LFO again closes it.
- There are five kinds of tune: tune, hook, slow tune, answers and riff. They follow the scene's chords. The style knob goes
  round, so turning left from the first style reaches them.
- EDIT in the part writer shows the song's key and scale, and the scene's chords. The first tune in a song chooses the key.
  Chords can come from a list of 12 progressions, or follow what you played. Written parts change to fit a new key or new
  chords. Notes you played or changed yourself stay as they are, until you press SEL on that clip.
- A copy has its own notes, so changing it does not change the original.
- A song holds 32 scenes and 2,048 notes.

## Build and test

`./build.sh test` builds everything for this computer and runs the tests. `./build.sh web` builds `dist/play/index.html`.
Both need clang and Python 3. The browser build also needs a WebAssembly linker, and finds the one Rust installs.

| Folder | What is in it |
| --- | --- |
| `core/song.c` | the song and the ways to change it |
| `core/shelf.c` | the songs kept on the instrument, and their titles |
| `core/write.c` | the part writer |
| `core/player.c` | playing and recording |
| `core/sound.c` | LOOM-8's engines, kit, delay, reverb and master, connected to the player |
| `core/app.c` | the controls and the 240 x 240 screen |
| `core/gfx.c`, `core/face.c` | drawing, and the doodads' faceplates. Only the parts of the screen that changed are painted, 40 rows at a time |
| `web/` | the browser page |
| `vendor/loom/` | LOOM-8's sound code, unchanged. `tools/vendor_loom.sh` copies it from a LOOM-8 checkout |

`./build.sh manual` makes the front page and the manual, `dist/index.html` and `dist/manual/index.html`, from `web/`. `tools/manual.c` runs the instrument to take
the screens and list the sounds. It also plays the steps of the manual's first song, and stops if one does something else.

## The FM-1 version

`fm1/` connects Doodads to the FM-1's screen, keys, knobs, sound and storage. It uses
[fm1-base](https://github.com/tidelands/fm1-base), which is not included here. The build needs these in `.toolchain/`:

- `fm1-base`, with its `bsp` folder filled in. Version 0.2 used commit `7bc43d4`
- JieLi's Linux compiler, unpacked in `jieli/toolchain`, and Docker to run it on a Mac

`./build.sh fm1` compiles it and checks its size and stack use. To make a file to install as well, it needs
`uboot.boot`, `cfg_tool.bin` and `cfg/eq_cfg_hw.bin` from JieLi's AC79 SDK in `.toolchain/ac79-sdk/cpu/wl82/tools/`. `./build.sh fm1sim` runs the tests in `fm1/tests/` in fm1-base's simulator.

`./build.sh fm1 0.2` builds version 0.2 and puts a page to install it from in `dist/`. `./build.sh fm1install` shows the site
on this computer only, at http://localhost:8138/install/. `./build.sh release 0.2` makes the files for the GitHub release: the
install file and all of its source. The page is fm1-base's installer, without its offer to replace the bootloader.

The program takes 415 KB of the 582 KB available. It uses 391 KB of memory and leaves 84 KB free.

The FM-1's two processor cores share the voices, and the second one also makes the echo and reverb. If there is still too
much to work out in time, Squelcher gets a simpler filter, and then at most eight notes sound at once until it catches up.
`tests/cores_test.c` checks that two cores play the same as one.

Songs are written to the FM-1's storage a second after a change. The new copy is written in full before the old one is
dropped, so a power cut leaves one or the other. `tests/store_test.c` cuts the power at random moments to check this.

## Not done yet

- Measuring how much of its time the FM-1 spends on the sound. Version 0.2 has only been checked by ear there.
- MIDI in and out.
- One of LOOM-8's 11 kits, Twill, is left out. It uses sampled 909 cymbals, which this build does not carry.

## Licence and credits

Doodads is under the GNU General Public License, version 3 only (`LICENSE`). The sound code is from
[LOOM-8](https://github.com/charlesvestal/fm1-loom) by Charles Vestal, mostly under the MPL 2.0. Its 303 and 909 code is
under GPL 3.0. `vendor/loom/LICENSING.md` lists each source and its licence. The screen font is Terminus by Dimitar Toshkov
Zhekov, under the SIL Open Font License 1.1.

The 909 drum models, the 909 kick, snare and clap samples, and the plate reverb come from
[9W9](https://github.com/athousanddetails/schwung-9W9) by athousanddetails. The 909 hat sample comes from
[ER-99](https://github.com/matthewcieplak/er-99) by Matthew Cieplak, under GPL 3.0.

The FM-1 version is built on [fm1-base](https://github.com/tidelands/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), under the MPL 2.0. Its install file also holds three files from JieLi's
AC79 SDK, under the Apache License 2.0. The [licences](https://goodgord.github.io/doodads/firmware/licences/) are beside it.

This project is not connected with M-VAVE, Korg or any other instrument maker.
