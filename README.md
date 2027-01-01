# WaxStax

A Linux DAW that shows the same music as piano roll, tab, notation and MIDI on one timeline.

**Status:** early. Opens MIDI files, shows each track in its own lane as a piano roll, sheet music, guitar tab or bass tab (change with the track's View button), and plays them with a plain built-in tone and simple synthesised drums. Tab fingering is chosen automatically (standard tuning) and cannot be edited yet. Sheet music is basic: no rests, ties, beams or key signatures. Plugins are not there yet.

Tracks open by name: piano as treble and bass clef; chorus, choir and vocals as sheet music; guitar, lead and rhythm as guitar tab; bass as bass tab; pads, synths and anything else as piano roll.

## Build and run

Written for [Aurora](https://getaurora.dev/), and needs `distrobox` and `git`.

```bash
git clone https://github.com/shift2076-creator/WaxStax.git
cd WaxStax
./scripts/setup.sh        # creates the "waxstax" container; run again after updates
./scripts/build.sh --run  # builds and opens the app
```

The first build downloads JUCE, so it needs an internet connection.

**Check by hand:** press Open, choose `examples/demo.mid`, then press Play. Notes appear, you hear them, and the orange line moves. Stop returns it to the start. Drag the triangle at the top of the line to move it; Play carries on from there. Hold Ctrl and turn the mouse wheel over the timeline to zoom about the cursor. Hold Alt and turn the wheel over a track to make it taller or shorter. The wheel pauses for a moment at the default height.

**Looping:** drag across the bar numbers to mark a loop, and press L to turn it on or off. With nothing marked, L loops the current bar. Click a bar number to clear the mark.

**Tablet control:** press Tablet. It shows an address and a 6-digit code. Open the address in the browser on a tablet on the same Wi-Fi and enter the code. The tablet has three pages (Control, Keys, Pads) and Settings. Open and Save show their file windows on the PC. Record plays the song and keeps what you play; each take, or each time round a loop, is one undo step, and drum hits go to a Drums track, added if the file has none. Pads are louder near the top, keys near their front edge. Pressing Tablet again offers Turn off; it is off each time the app starts.

The connection is plain HTTP, so use it only on a network you trust: someone watching that network could read the code. Ten wrong codes lock it until it is turned off and on. If the tablet cannot reach the address, the PC's firewall may be blocking port 8123 (`sudo firewall-cmd --add-port=8123/tcp` opens it until restart).

**Key and tempo:** the bar above the tracks shows the key, tempo and time signature stored in the file, and starts a new block where any of them changes. A file with no key in it says so.

**Editing notes:** in a piano roll (View, then Piano roll), click to add a note, or click and drag to set its length. Drag a note to move it, or its right end to resize it. Right-click or Delete removes it. Notes snap to sixteenths. Ctrl+Z undoes, Ctrl+Shift+Z redoes, and Ctrl+S or Save as writes a MIDI file. Editing is off during playback. While playing, only tracks with notes on screen are shown; when stopped, every track is shown. Tracks keep their order and slide open or closed without changing size. Close and reopen the app, press Open: it starts in the folder you last opened from (saved in `~/.config/WaxStax`). Guitar opens as tab, Piano as treble and bass clef, Bass as bass tab.

**Check the tablet by hand:** connect, open a file, and check Play, the swipe strips, Loop and Fit tracks change the PC window. Record a few pads, press Stop, then Undo.

Tests, after building (inside the container: `distrobox enter waxstax`):

```bash
ctest --test-dir build --output-on-failure
```

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com) 9.0.7, used under its AGPLv3 option. Music symbols come from [Noto Music](fonts/OFL.txt) (SIL OFL 1.1).
