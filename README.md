# WaxStax

A Linux DAW that shows the same music as piano roll, tab, notation and MIDI on one timeline.

**Status:** early. The app opens an empty window. MIDI import, piano roll and playback come next.

## Build and run

Written for [Aurora](https://getaurora.dev/), and needs `distrobox` and `git`.

```bash
git clone https://github.com/shift2076-creator/WaxStax.git
cd WaxStax
./scripts/setup.sh        # once: creates the "waxstax" container
./scripts/build.sh --run  # builds and opens the app
```

The first build downloads JUCE, so it needs an internet connection.

**Check by hand:** a window titled WaxStax opens, and closing it exits the app.

## License

[AGPL-3.0](LICENSE). Built with [JUCE](https://juce.com) 9.0.7, used under its AGPLv3 option.
