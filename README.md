# Journey in Perspectives

Explore a drawing from the point of view of the hand that made it, an observer remembering it, or a model of the person holding the pencil. This native Windows prototype projects a graph of 40 interconnected points into a navigable 3D view. Seven observer profiles weight the same sixteen coordinates differently.

## Build and run

Install Visual Studio with Desktop development with C++ and a recent Windows SDK including C++/WinRT. Use an x64 Windows desktop. From the checkout in PowerShell run

```powershell
cmd.exe /d /c build.cmd
.\build\JourneyInPerspectives.exe
```

The script finds MSVC with vswhere, compiles a C++20 executable, copies universe.json beside it and runs the model tests. Keep those two files together. To rerun tests, use the following command. Exit code 0 means success.

```powershell
(Start-Process .\build\JourneyInPerspectives.exe -ArgumentList '--test' -PassThru -Wait).ExitCode
```

Visual Studio can also open the folder as a CMake project. Use MSVC and an out-of-source build under out. Rendering uses Direct3D 11, Direct2D and DirectWrite with a WARP fallback.

## Travel through a point

Hover over a neighboring point or its label and scroll forward. The first wheel step locks onto that destination. Its own live network opens inside a curved lens as nearby points sweep outward. Pause halfway to look around, reverse the wheel to withdraw, or continue through (five standard wheel steps). Press Escape to cancel a partial approach.

After arrival, scroll back at the default zoom to return or use Backspace. Scroll over empty space with no neighbor selected to adjust magnification. R recenters the camera. H gives the scene the full window. In Compare, each observer sees the same destination through its own projection.

The light filaments, shells and glints are generated at render time. Camera angle, observer, point and simulated time affect the surrounding light. These artistic cues are separate from the navigable points, which have name labels. No generated image files are required.

For a second build while the main window is open, run `cmd.exe /d /c build.cmd preview`. The second executable and its JSON file go in `build\preview`.

## Keyboard navigation

Press **V** for the shortcut guide on laptops. Select a point with Left or Right. Tap Up or Page Up five times to fly inside, or hold the key to finish one passage. Down or Page Down reverses it. When the center is selected, the same keys magnify the view or retrace a visit. Enter jumps directly to the selected point. Escape cancels an approach.

| Keys | Action |
| --- | --- |
| I / K, J / L | Tilt and turn |
| + / − | Adjust magnification without entering a point |
| W / S, A / D, Q / E | Move forward / back, left / right, down / up. Taps and holds both work |
| 1, 2, 3, 4 | Select Physical, Somatic, Informational or Subjective axes and re-enable that space if hidden |
| [ / ] | Lower or raise active influence by ten percentage points. Tap for the last step to zero |
| O / P | Choose primary or secondary observer. P opens Compare |
| B | Open bookmarks to save or restore a view |
| Up / Down, Enter, Escape | Highlight a menu item, choose it or dismiss the menu |
| Comma / period | Pause and step time backward / forward |
| F / T | Cycle playback speed or toggle trails |

## First journey

1. Begin at William. Click Drawing to inspect it and click again to enter.
2. Follow AI → Mirror → William. Backspace retraces your visits, even around a cycle.
3. From William follow Memory → Echo → World. Choose Atlas in the top menu, enable Compare and select Echo on the right. Press Space. Both panels share one clock, camera and point of focus.
4. Drag Physical all the way left. Its points and four coordinates disappear from the projection. If the focus disappears the view moves to a visible neighbor or another visible point. At least one space stays active.
5. Click Informational. Rotate the view and watch Association, Abstraction, Relevance and Certainty change direction on the compass. Home restores the starting view.

| Input | Action |
| --- | --- |
| Click, then click again or press Enter | Inspect, then enter a point |
| Left and right arrows | Select nearby points, including ones outside the viewport |
| Right drag and scroll wheel | Rotate, zoom or travel through a point |
| W / S, A / D, Q / E | Move forward / back, left / right, down / up |
| R, Backspace, Home | Recenter, go back, start over |
| Tab or click a space title | Switch the active coordinate frame |
| C, H, F1 | Compare, hide panels, open help |
| Space, timeline, speed button | Play or pause, scrub, cycle forward / fast / reverse |
| Bookmarks | Save or restore up to eight local views |

## How the model works

The active point sits at the origin. Strong curves lead to its outgoing neighbors. Fainter curves connect related neighbors. Fading tails sample earlier positions in the repeating simulation. Axis bars show the selected point's original values. A fourth direction W is projected obliquely into each three-axis frame. Relative distances are compressed for legibility, so screen distance is only a visual cue.

Edit universe.json and rebuild to change the demo. Each node has a unique name, a group from 0 to 3, a note, outgoing links by name and 16 hexadecimal digits in coords. Each digit represents one value from 0 to 15. Observer gains follow the same order.

| Group | X | Y | Z | W |
| --- | --- | --- | --- | --- |
| 0 Physical | Position | Extension | Depth | Time |
| 1 Somatic | Sensation | Intensity | Valence | Persistence |
| 2 Informational | Association | Abstraction | Relevance | Certainty |
| 3 Subjective | Identity | Intention | Attention | Awareness |

Each contribution uses the observer gain, the group slider and an emphasis on the active frame. The timeline adds a deterministic cyclic variation to coordinates over 36 seconds at normal speed. The graph, observer weights and motion are illustrative. No personal records, live AI, measured probabilities or external services are involved. The executable reads its adjacent JSON and stores bookmarks locally in %LOCALAPPDATA%\JourneyInPerspectives\views.txt.

The tests check graph reachability, observer differences, time variation and periodicity, all 15 nonempty space filters, hidden coordinates, isolated points, partial zoom, cancellation, destination locking, keyboard controls and navigation history.
