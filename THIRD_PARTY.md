# Third-party assets

| Asset | Where | Licence |
| --- | --- | --- |
| **Inter** by Rasmus Andersson (`Resources/fonts/Inter-*.ttf`) | bundled into the plugin so the panel looks identical on every machine | SIL Open Font License 1.1 — full text in `Resources/fonts/Inter-LICENSE.txt` |
| **JUCE** 8.0.15 | fetched by CMake at configure time, not vendored | JUCE licence (AGPLv3 or commercial) — see <https://juce.com/legal> |

If you ship a closed-source build, JUCE requires a commercial licence; this
repository relies on the AGPLv3 option, which is compatible with the MIT licence
of BeatBridge's own code above.
