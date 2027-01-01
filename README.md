# WaxStax

A Linux DAW that shows the same music as piano roll, tab, notation and MIDI on one timeline.

**Status:** early. Opens MIDI files, shows each track in its own lane as a piano roll, guitar tab or bass tab (pick with the track's View button), and plays them with a plain built-in tone. Drum notes are shown but silent. Tab fingering is chosen automatically (standard tuning) and cannot be edited yet. Notation and plugins are not there yet.

## Build and run

Written for [Aurora](https://getaurora.dev/), and needs `distrobox` and `git`.

```bash
git clone https://github.com/shift2076-creator/WaxStax.git
cd WaxStax
./scripts/setup.sh        # creates the "waxstax" container; run again after updates
./scripts/build.sh --run  # builds and opens the app
```

The first build downloads JUCE, so it needs an internet connection.

**Check by hand:** press Open, choose `examples/demo.mid`, then press Play. Notes appear, you hear them, and the orange line moves. Stop returns it to the start. On the Guitar track press View and tick Guitar tab: fret numbers appear under the notes.

Tests, after building (inside the container: `distrobox enter waxstax`):

```bash
ctest --test-dir build --output-on-failure
```

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com) 9.0.7, used under its AGPLv3 option.
