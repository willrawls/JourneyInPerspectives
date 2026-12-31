# Journey in Perspectives

Explore a drawing from the point of view of the hand that made it, an observer remembering it, or a model of the person holding the pencil. This native Windows prototype projects a graph of 40 interconnected points into a navigable 3D view. Ten profiles weight the same 100 coordinates differently. Pick your own perspective, Atlas, Echo, Iris, Newton, Mercury, Aster, Sage, Gaia or Janus.

## Investigate a connection

Select a point and choose **Investigate** or press **Ctrl+Q**. Journey looks two links beyond the target for up to three indirectly connected ideas. It favors multiple paths and discounts common hubs. These are leads to examine. Graph proximity alone cannot establish a claim.

Edit up to 2,000 characters. Enter adds a line and Ctrl+Enter continues. Review the proposed public question and remove private terms. After confirmation, the configured OpenAI model receives two separate requests. Only the edited question goes to the web-enabled request. Search terms can be reformulated by the model. The second request receives cited findings, the view, observer names, projected axes and relevant material from nearby nodes, including excerpts. It has no web tools. Both requests and web searches may incur charges. Choose a model in F6 that supports web search and structured outputs.

The resulting investigation opens in your PDF reader. It explains a possible overlooked connection, compares evidence and rival explanations, and suggests what to observe next. Click a citation to inspect the original source. Journey checks citation identifiers against returned links. You still need to check whether the source supports the interpretation. Without a completed search and usable citations, no report is saved.

## Offline help PDF

Press **F1** and click **PDF** beside **All controls**. Journey saves and opens a timestamped field guide with clickable contents, bookmarks, every help topic and the full controls reference. It uses the active collection's PDFs folder or the library PDFs folder when no collection is selected. No network connection or API key is required.

## Windows installer

[Download the latest x64 installer](https://alreadyhere.training/journeys/latest) and run it on Windows 10 or 11. Setup installs for your account and always adds Journey in Perspectives to Start. Choose the desktop shortcut and taskbar request independently. Windows controls pinning. If the prompt is unavailable, right-click the running app on the taskbar.

Setup skips the shortcut options when Journey already has a desktop shortcut. It skips the key page when a nonblank `JIP_CHATGPT_TOKEN` is available in the installer process, Windows user environment or machine environment. It leaves that key in place. Otherwise, leave the masked API key field blank to explore offline. An entered key replaces your Windows user environment variable `JIP_CHATGPT_TOKEN`. It is readable by programs running as you and remains after uninstall. Use F6 → Environment to use it. Restart any already-open copy of Journey to pick up the change. Online analysis and writing may incur API charges. Python, Tk and PDF support are included.

To package from source with Visual Studio C++, Windows SDK 10.0.26100 and Python 3.14 x64 with Tk, run `./package.ps1 -Version 1.9.0` in PowerShell. It downloads build dependencies under build and creates `build/JourneyInPerspectivesSetup.exe`. Run `./test-installer.ps1` in PowerShell 7.4 or newer on a clean test account to check silent installation, shortcuts, rendering, bundled dependencies and removal. Publish that filename on the latest stable GitHub release to update the web link.

## Collections, prompts and updates

**Collections** (Ctrl+C, Ctrl+L or F6) opens the source library. Pick a collection and click **Explore latest** to return to its latest applied reading without running another pass. F7 returns there and Home faces that reading. The choice persists across launches. All collections stay connected. To start another, choose **New collection**, name it, then use **Add files**. Review an analysis and choose **Apply and explore** to add it to the network.

**Prompt** (Ctrl+Shift+P) creates a local snapshot for conversation outside Journey. It includes the focus, group weights, ordered axes, gains for every observer, live values, pivots, links, interpretations and representative terms. Check the box for all active terms, nearby word weights and node coordinates. Review the text before copying it into a new chat. Source titles, derived names and interpretations may be identifying. A large network may exceed the receiving chat’s limit.

The installed Windows app checks the public GitHub release on normal startup. If a newer stable version is available it asks before downloading from the public link. It checks the size and SHA-256 against GitHub before closing Journey and opening interactive Setup. Finish recording, replaying and editing first. Offline checks fail quietly. No API key is required.

## Help and The Intelligence

**F1**, **V** or **Help** opens the guide. Shortcuts comes first. Click a topic or use Up and Down to see its purpose, controls and a suggested experiment. Esc closes it.

Your point and **The Intelligence** link both ways, even when source terms fill the room. The Intelligence uses the existing AI identifier to preserve recordings and applied readings. Links to patterns, signals, uncertainty, perspective and relation offer ways to explore how an interpretation forms. Ctrl+G includes the original network.

## Share a library

**Export** or **Ctrl+E** creates an indented UTF-8 `.journey.json` file. Give this file to someone running the same version of Journey. The app does not upload it. The linked node sets, dimensions, weights, terms and perspectives travel together in creation order to keep replay IDs stable. Select individual journeys and reports, optionally include bookmarks and use **Review text** before exporting. **Clear** clears the recording and PDF selection. The network and its cached panoramas remain included. Packages support up to 256 MB, including image data.

Source files, raw text imports, the original photo, logs, credentials, settings and the explorer profile are excluded. A point may retain one short supporting sentence. Turn off supporting sentences to omit those excerpts. Names, interpretations, titles and text in chosen PDFs may still identify people. Report pages travel as printed text and positions. Import rebuilds the PDFs with local fonts so active PDF objects and embedded files never travel. Some decorative details may differ. Sharing requires Python 3.13+ with Tk. Install Pillow for images and `pypdf` and `reportlab` for PDFs.

**Import** or **Ctrl+O** lets you open a package or a previously installed copy. Validation checks the graph and replays before making a copy available. Each import opens as a separate library with its own bookmarks and journeys. **Show PDFs** opens its reports. No source book or API key is needed to explore and replay it.

Files live under `%LOCALAPPDATA%\JourneyInPerspectives\PerspectiveSources`.

| Folder | Contents |
| --- | --- |
| `<collection>\PDFs` | Single-collection reports |
| `PDFs` | Reports spanning collections or without an identified collection |
| `Exports` | Shareable packages of the linked library |
| `Imports\<id>` | An independent library with its own `PDFs` and `Journeys` |

Existing reports stay where they were saved. Previously used folders are searched for Journey PDFs. Use **Add PDFs** for older reports elsewhere.

### Read a shared file

Open `.journey.json` in any text editor. JSON is standard. The `JourneyInPerspectives/2` data structure is specific to this app. Import also accepts the older `.jipack` ZIP layout. Export writes JSON only.

- `paintings` maps matching labels to base64 JPEGs. Each label appears once. Import validates the labels, format and 1536 by 768 dimensions before saving the files locally. Older packages without paintings still open.
- `contents` is a reader’s index of collections, routes and reports. It is rebuilt on export. Edits to this summary do not change a recording.
- `reports` contains pages of printed text with named layout fields. `bookmarks` holds saved viewpoints.
- `network` lists applied readings and perspectives in creation order. `names` maps the original index order to readable names. Keep these in order to preserve replay compatibility.
- `journeys` groups visits by point and observer. The first frame of each visit gives its full state. Each later frame supplies only changes. `atMs` is elapsed time in milliseconds from the start of the recording. A missing field keeps its previous value. An empty `pivots` object clears all pivots.
- `libraryId` is a decimal string so JSON editors preserve all 64 bits. Internal live recordings keep their original format.

## Interpret a step

Click **Interpret** at the upper right or press **Ctrl+I**. Select a neighbor or start approaching one to read the path from your current point to that neighbor. Once inside, the last distinct point supplies the starting place. With no previous point the report covers the current one alone. During replay this pauses the journey. Compare includes both observers.

The PDF has exactly four pages. A fictional story opens the report, followed by The Intelligence’s interpretation, an analysis of the available evidence, and a competing reading with a small experiment. The profile name in the path is typeset locally. The API receives the points, their relevant text, observer names, active dimension and strongest projected axes. These associations describe the simulation.

Story and both Interpret commands save automatically under the collection’s PDFs folder. Each approved interpretation saves a new file there and opens it in your PDF reader. Interpret uses the model and key settings from F6 and the same Python dependencies as Story. It works without a book.

## Story

With an applied reading, click **Story** or press **Ctrl+S**. Review the request and approve it to generate a short account narrated by The Intelligence of how an initial reading changes. It examines a less obvious connection, another possible explanation and a practical consequence. The app creates a timestamped PDF and offers to open it. Story targets three pages and rejects output longer than five pages or text that cannot fit.

The active book point, term or axis determines the reading. A book observer, active collection or latest applied reading supplies a fallback. The request includes the selected viewpoint, point, summary, dimensions, related meanings, interpretations and incoming and outgoing links to other analyzed collections. It uses the OpenAI model and key settings from F6. API charges may apply. In source builds, Story requires Python with Tk, ReportLab and the Windows Georgia and Segoe UI fonts. Install the PDF dependencies with `python -m pip install reportlab pypdf`. Run `python -m unittest test_story` for offline tests.

## Your name

On first launch, type your name and press Enter, or keep **You**. Change it later with **Ctrl+N** or **Your name** in the observer menu. The starting point and default perspective share this display name. It stays in `%LOCALAPPDATA%\JourneyInPerspectives\explorer.txt` for this Windows account. The network uses a stable identifier, so changing the display name preserves bookmarks and links. Source text and quotations keep their original wording.

## Interpret a book with F6

Open **F6** or launch with `--library`. For source builds, the optional source window requires Python 3.13+ with Tk and pythonw.exe on PATH. Install PDF support with `python -m pip install pypdf`. Run `python -m unittest -v test_interpret` to exercise file handling, validation and the library offline.

1. Choose **New collection**, give the folder a name, then choose **Add files** to select one or more UTF-8 text or Markdown files, DOCX manuscripts or text-based PDFs. Use **Add files** for another volume. For blank or garbled PDF text, Journey tries offline Windows OCR using your installed language support. Check OCR quotations against the page, especially names and diacritics. The DOCX reader uses the main document body.
2. Choose **Environment** to use JIP_CHATGPT_TOKEN, **Ask each time** for a masked single-pass API key, or **Set system key** to open an elevated Windows prompt. Select **System key** to read the machine value directly. Saving replaces the machine value and exposes it to all users on the computer. The app never falls back to OPENAI_API_KEY.
3. **Analyze / refine** shows the text size and estimated request count. Accepting sends text to the OpenAI Responses API using the selected model, along with network names, connections, observer subjects and the last applied interpretation of this collection. Requests set store=false. API charges apply. Only share material you are authorized to send.
4. The analyzer extracts evidence from overlapping passages of up to 32,350 characters and compares it with the graph. Each proposed axis has a meaning, an existing dimension, and reasoned links. Each viewpoint has a parent observer and subjects. File.passage labels identify excerpts. The app checks quotations against normalized source text and validates references. Review the reasoning yourself. Exact quotations can still be misinterpreted.
5. **Apply and explore** opens the first proposed point and perspective in cruise mode. **O** and **P** select viewpoints. Read the full analysis again with F6. Repeating a pass reuses verified excerpts for unchanged passages and asks the model to reassess the previous interpretation. Select **Reread files** to start a fresh evidence pass. The pass selector compares earlier readings without reapplying them. **F7** or the launch argument `--latest` opens the selected collection’s most recent applied reading. **F8** shows the current perspective, its interpretation and a verified excerpt. Use the arrows to browse perspectives and dimensions, Enter to explore one, or Esc to dismiss the card. Accepted entries persist across runs. Closing keeps the proposal for later review.

Files are copied under `%LOCALAPPDATA%\JourneyInPerspectives\PerspectiveSources\<collection>\Originals`. Each submitted pass has its own JSON file there in the collection folder. The application replays accepted revisions in observers.jsonl alongside manual imports. F3 remains an offline text importer and also copies files to a collection named after the file stem. These local files contain source content and are not encrypted by the app.

The model defaults to **gpt-6.3-astra** with low reasoning effort (Light). Select a model or enter another Responses API ID with structured output support. Use **auto** to omit reasoning settings. **Save settings** persists model, effort and key mode locally. API keys are excluded. Verified excerpts are stored in each collection's Excerpts folder, keyed by passage content. Changing effort or model keeps matching excerpts.

**Resume analysis** continues a stopped reading after restarting Journey. Leave **Reread files** unchecked, including when resuming a fresh pass. For an interrupted Add files operation, select the same batch again. Journey saves extracted pages, file text, evidence, corrections, proposals and the completed term index locally. A failed request can be retried and may incur charges again. If exact copying fails, Journey asks the model to select numbered spans and inserts their text locally. No pass is applied until you choose **Apply and explore**.

The collection's private Progress folder contains source text and pending work. Keep it with the collection. Changing files, applied history or network inputs invalidates the pending proposal. Unchanged passages can still supply verified excerpts. **Analyze again** starts a replacement for the saved proposal after confirmation.

Use **Open log** in F6 for analysis.log under the application data directory. Logs rotate at 1 MB with three backups and include stages, request IDs, token counts, validation and error categories. The logger excludes API keys, source text and model answers. Run `--check-library` to render the latest reading and the imported axes and observers in a hidden window. It requires an applied reading.

## From sketch to space

**F2** opens a local photograph of the sketch. On first use choose a square JPG or PNG. Click a ring or use arrows and Enter. The four shortcuts are **1** Relation, **2** Paper, **3** Feeling and **4** Drawing. These are interpretive entry points. In Drawing, **F5** alternates between the original photo and the painting. Launch with `--sketch` to open the notebook directly.

**F4** toggles axis cruise. Hold a key to pivot, or hold Shift with it to reverse. The sixteen keys run from 1 through 9, then 0, minus, equals, left bracket, right bracket, semicolon and apostrophe on a US keyboard. Multiple keys work together. **Z / X** page backward and forward. The panel tracks the selected point through the primary observer. **Value** is the signed coordinate used in projection after time, observer gain, space influence, page emphasis and pivots. Zero means neutral. **View** is the angle between the positive axis and the viewing direction. Turning changes this angle. The last manual pivot appears below the bank. Space plays or pauses simulated time.

The map’s cruise wheel shows every dimension clockwise from the top. Positive coordinates extend outward and negative coordinates inward, with compressed lengths for readability. The legend labels up to five original and eight source axes, ranked separately by absolute contribution with the last selected axis pinned. Narrow views show just the wheel. **F9** lists every axis by name and value. Use arrows or Home and End to select, Enter to jump to its bank and F9 to close. Compare uses separate wheels for each observer. Launch with `--latest --play` to start the latest reading in motion.

**R** resets pivots and camera in cruise. Toggle F4 off for regular number, bracket and zoom shortcuts. Bookmarks retain angles.

Each pivot rotates the weighted coordinates in a plane before projection. Built-in axes pair with the next coordinate within their group, wrapping at 25. Added axes pair with successive informational coordinates. Inside a point the room turns around the projected axis while the camera stays under your control. Hidden groups stay off.

## Adding a text source

At the desired point, choose an observer with **O**, then press **F3**. Try the included sketch.txt. Each nonblank UTF-8 line becomes a point, an informational dimension and an observer derived from the active one. Write a short title followed by a vertical bar and an observation, or use ordinary text with the first 20 characters as its title. Duplicate titles get numbered. Import up to 128 observations of 2048 characters each per file, up to 512 KiB.

The importer links each observation back to the current point. It matches whole names in the text against existing and newly created points, including later lines. Lines sharing a named existing subject also connect. Named dimensions gain emphasis. This is local name matching, so use exact subject names for reliable links. The app opens the first new point and its perspective in cruise mode. Use O or P to revisit the perspectives.

The photograph and source text stay under %LOCALAPPDATA%\JourneyInPerspectives in original.jpg and observers.jsonl. Importing the same file again adds another set. The public repository includes only the illustrative sample.

## Exploring the words of a book

Inside a point, labeled axes radiate from your position. Gold indicates source dimensions, white marks the selected axis, and + or − identifies the pole facing you. The room labels up to nine axes (five in a narrow pane). Use **F9** for the full list. Select a label or press its cruise key to emphasize that axis. Hold the key to pivot, Shift to reverse. **Shift + Enter** enters the active source dimension. **N** toggles the interpretation card. Your choice survives navigation, replay, and restarts.

### Node pictures

**Ctrl+M** opens picture settings. Every interior has a local illustration. Visit Memory to see a bundled panorama offline. Both network modes start off. Choose **Paint panoramas** to generate an original visual metaphor with the OpenAI Image API. The app sends a short node label with a style prompt. The explorer node uses a generic silhouette. This background mode uses JIP_CHATGPT_TOKEN in the process environment or machine registry and can incur API charges each time the app runs. It does not prompt for a key per image. The limit starts at 12 requests per launch and can be set from 1 to 500. Save again to retry after a failure.

One request runs at a time. The queue gives the approached node priority over the current node, selection and likely destinations ranked by the observer's live axis weights and term affinities. The active request finishes first. Panoramas use the full sphere, fade in and follow the camera and wave colors. The remaining queue covers every axis and active term in this collection, plus original points. The current axis can be viewed by clicking its label or pressing its pivot key. Select a different point to follow that point’s image. Local illustrations fill in until new artwork is ready.

The bottom bar shows how many distinct labels have paintings. Open **Ctrl+M** to see the list. Check **Pause queue** and save to finish the current request and hold the rest. Clear the checkbox and save to resume. Select an entry and click **Regenerate selected** to request a paid replacement. The previous painting remains until the replacement succeeds. Generation stops at your request limit. Raising the limit or restarting allows more requests.

Panoramas live in `PerspectiveSources/<collection>/Paintings`. Imported editions have their own Paintings folder. The shared NodePictures directory supplies missing copies across collections. ASCII case and repeated spaces are ignored. Memory, Memories and Remembering now have separate images. A replacement updates the current collection and shared copy. Other saved collections retain their own copies.

### Reading line weights

Thicker connections mean stronger associations. A term’s recorded axis affinity or word co-occurrence is used when available. For links without a numeric weight, Journey estimates strength from direct coordinates and overlap across the observer’s weighted dimensions. A line tapers toward the endpoint given less weight by the observer. Selection changes brightness. The lines are visual comparisons within this model.

### Bing previews

Turn on Bing Images to search after resting inside a node for 0.6 seconds. The default is off. Transparency starts at 10% (90% opacity before lighting). At 100%, searches stop. The picture follows the camera and takes its tint from the room's energy waves. The reverse side mirrors the front, with a soft fade near the poles.

The helper sends short node labels, including source terms, to Bing. The explorer node uses a generic silhouette query. No AI key is required. The helper requests filtered wide previews from public Bing Images results. Matches and filtering are imperfect and page changes can interrupt lookup. Missing pictures leave the existing background in place. Check rights before reusing any picture.

Up to 100 JPEG previews and their source links are cached under `%LOCALAPPDATA%\JourneyInPerspectives\NodePictures`. Close Journey and remove this folder to clear the cache. Bing previews stay outside collection exports. The Windows installer includes Pillow. For a source build install Pillow in the Python environment used by pythonw.exe.

Mint points are words or two-word phrases extracted locally when you analyze a source. The index uses sentence overlap with the existing interpretation, term frequency and distinctiveness to choose terms. The seven highest-ranked terms share the room with related graph points. Rankings reflect the active axis, current point, observer subjects and reading, and terms found in the same sentences. They are estimates, not measured probabilities. Enter a term and use **F8** for its passage, occurrence count and relative associations.

**Y** creates your own perspective starting with the selected term. Add subjects with Tab and save with Enter. Use **O**, **P** and **C** to compare observers. The same source can bring different terms forward in each pane. Older analyses without a term index can be indexed by applying a new reading.

## Across books

**Ctrl+B** opens a side-by-side comparison. Use **Tab** to switch between links across dimensions, inherited perspectives and words or phrases in both active indexes. Up and Down browse pairs. Left and Right select a book. Enter visits the chosen point or compares both observers. Esc closes the comparison. Launch with `--connections` to open it immediately.

Dimension links come from explicit analysis relationships. Perspective pairs show which earlier observer a later one builds on. Term counts refer to occurrences in each book. Association scores are normalized within each book, so equal scores need not reflect equal frequency. Only terms selected for both indexes appear here.

## Inside a point

With an applied reading, launch and **Home** put you inside your own point facing the selected reading, using your perspective. The opening view keeps source terms and dimensions and hides the original demonstration neighbors. **Ctrl+G** toggles the original links. **F7** enters the reading with its own observer. Without an applied reading, the app opens on the original map. **M** switches between map and room. Look around with **I J K L** or drag with either mouse button. A full turn returns to the same scene. Look straight up or down to see the poles. The dots, ribbons and linked points share a spherical environment. Edge arrows show where to turn. Left and Right aim the primary view at successive neighbors. Compare keeps the second observer on the same heading.

Press **N** to hide the current point's interpretation, **H** to hide the control panels, and **G** or **F11** to switch between full screen and a window. **M** returns to the map without changing your current point. **1–4** select a space and **Z / X** step through its five pages of five labeled axes. All enabled dimensions contribute, with extra weight on the current page.

## Moving backgrounds and illustrated rooms

Imported points and terms open into a moving panorama. The point's name, dimension weights and observer shape the pattern and colors. As you move, nearby dust shifts faster than the distant bands of light. Zoom eases in and out. Switching points or observers blends from the last visible background, even when you switch again during a transition.

**Ctrl+Space** or **Drift** freezes and resumes ambient motion independently of the simulation. **Ctrl+D** switches imported rooms between generated panoramas and linked artwork. Both settings reset on launch. For an unobstructed view, use **H** and **U**. Drift pauses when the app loses focus.

Each original node keeps its illustration. The renderer wraps it across the forward hemisphere, blends an observer-specific neighbor into the rear hemisphere and shades the poles. This is a spherical projection of illustrations with a 3D network over it. The ten observer profiles share the paintings and differ in color, framing, direction, dimensional weighting and subject links.

In the original demo, press **M**, then **C**. Choose Atlas with **O** and Echo with **P**. Inside your starting point, Atlas favors Drawing and Echo favors Memory. **0** turns halfway around to show the linked painting. **9** follows the primary observer’s featured connection. You can also click either card’s link. **U** hides the network overlay inside nodes, and **H** hides the panels.

## Add a perspective

1. Choose a starting observer with **O**, then select a subject in the network.
2. Press **Ctrl+P** or **Y** and type a new name. The selected point starts the list of subjects.
3. Switch between **Subjects** and **Axes**. Use **Up / Down** to browse. Click a row or press **Tab** to toggle it. Each **Random:** button (5–12) clears both selections and picks that many distinct axes from the full network.
4. Press **Enter** or click **Save and switch** to save the new perspective. Both the perspective editor and name dialog stay open on other clicks and Escape. Clear the name and press Enter to leave without saving.

New profiles inherit the primary observer’s weights and visual settings. Selected axes get full weight. Other axes retain 45% of the inherited weight plus any contribution from selected subjects. They are stored locally in `%LOCALAPPDATA%\JourneyInPerspectives\observers.jsonl`. Names in that file refer to existing nodes and observers. Keep the base profile before its descendants. The editor adds profiles without modifying the shared graph.

Outside a source neighborhood, the featured destination must be a visible outgoing neighbor. A directly linked subject has priority, followed by a neighbor leading toward one of the observer’s subjects, then affinity across active dimensions. The current painting continues around the room if there are no eligible neighbors.

## Edit or delete a perspective

Open **O** or **P** and scroll or press **End** to find custom perspectives. Click **Edit** or highlight a row and press **F2**. The editor restores the original base and the current name, axes and subjects. Press **Ctrl+A** to replace the name. Click selected items to remove them. Use **Previous** and **Next** for longer lists. Enter saves changes in the same observer slot. Clearing the name and pressing Enter discards edits.

Click **Delete** or press the Delete key in the chooser and confirm. Built-in and source-generated observers are protected. Deleted profiles disappear from the chooser and future generated journeys. Original keys, names and revision history remain in the library and can travel in shared packages so recordings and dependent perspectives still resolve. Review package text before sharing.

## Build and run

Install Visual Studio with Desktop development with C++ and a recent Windows SDK including C++/WinRT. Use an x64 Windows desktop. From the checkout in PowerShell run

```powershell
cmd.exe /d /c build.cmd
.\build\JourneyInPerspectives.exe
```

The script finds MSVC with vswhere, compiles a C++20 executable, copies universe.json and the art directory beside it and runs the model tests. Keep all three together. To rerun tests, use the following command. Exit code 0 means success.

```powershell
(Start-Process .\build\JourneyInPerspectives.exe -ArgumentList '--test' -PassThru -Wait).ExitCode
```

Visual Studio can also open the folder as a CMake project. Use MSVC and an out-of-source build under out. Rendering uses Direct3D 11, Direct2D and DirectWrite with a WARP fallback.

Run the hidden Windows rendering check with `(Start-Process .\build\JourneyInPerspectives.exe -ArgumentList '--render-test' -WindowStyle Hidden -Wait -PassThru).ExitCode`. It reads back each of the 40 scenes, checks for distinct rendered output, and exercises observer changes, rotation, comparison and a partial approach. Exit code 0 means success.

The ten PNG sheets in `art` each contain four scenes. The node’s zero-based `art` index selects the sheet by integer division by four, then the panel in reading order. Both build paths copy these files. No online service is needed to view them.

## Record and replay a journey

Click **Record** or press **Ctrl+R**. Explore, then click **Stop recording** or press **Ctrl+R** again. Normal window close also saves an active recording. **Journeys** or **F10** opens a separate list with dates, durations and destinations. Double-click a journey or select it and choose **Replay**.

- **Space** pauses or resumes replay independently of simulated time.
- **Enter** or **Explore here** continues from the current frame. Back returns to the point you left before replay.
- **Esc** exits replay and restores your previous view.

**Interpret** inside the Journeys window tells the complete selected recording in first person. The narrator follows the recorded observer, even if the current observer is different. Returns and changes of observer appear in order. Each page covers up to eight visits with the same narrator and includes the route and replay times. Interpret during playback still covers only the current step.

The dialog shows the estimated page and request counts before sending the route, observer context, timings, selected points, axes and supporting text to the configured model. Long recordings use multiple requests with the opening, previous chapter and earlier findings for continuity. The PDF opens automatically. The observer explains how the evidence changes their reading, using available supporting passages and reasons for the links between visits.

Local files in %LOCALAPPDATA%\JourneyInPerspectives\Journeys store timed camera and scene state, including partial approaches, observer comparisons, time and pivots. No screen video, audio or book text is recorded. Playback uses the current library. Later changes to associations can change the scene. If point, perspective or dimension identifiers no longer match, replay is refused.

### Collection journeys

**F10** or **Ctrl+J** shows the selected collection. New recordings are stored separately per collection. An empty collection starts with an empty list. After applying an analysis, opening Journeys or Export creates eight recordings locally. **Generate** adds 1–32 at a time. Choose 1 to 30 whole minutes per new recording (default 3). Each minute adds five linked visits. The planner favors strong relationships, terms that occur together and less traveled branches. It backtracks immediately only at dead ends. The eight starter recordings keep their original short format. Each route starts on a dimension in the collection. The generator varies observers, follows links and term affinities, and favors less visited paths. Small graphs can repeat points.

**Delete** asks before moving the selected file to the Windows Recycle Bin. Removing a tour leaves its route in the local generation history so it will not be automatically replaced. **Earlier journeys** shows recordings made before collection-specific storage. Export selects the current collection’s recordings and leaves earlier ones available to select separately.

### Named observer journeys

For a curated replay, save a UTF-8 JSON array in %LOCALAPPDATA%\JourneyInPerspectives\tours.json. Each item has a `title`, an `observer` other than the explorer and a `points` array of linked internal point names. For example, `[{"title":"Signal trail","observer":"Echo","points":["AI","Echo","Memory"]}]` follows two existing connections. Run `JourneyInPerspectives.exe --compose-tours` once. This creates local recordings with ten seconds per point and refuses to overwrite existing titles. `--check-tours` verifies observer, sequence and timing, then renders samples. Use F10 and Earlier journeys to open them from a collection.

## Travel through a point

Hover over a neighboring point or its label and scroll forward. The first wheel step locks onto that destination. Its own live network opens inside a curved lens as nearby points sweep outward. Pause halfway to look around, reverse the wheel to withdraw, or continue through (five standard wheel steps). Press Escape to cancel a partial approach.

After arrival, scrolling backward widens your view within the same point. Scrolling forward restores normal zoom before approaching a neighbor. **Backspace** or **Back** restores the last visit, including its camera, observer, time and pivots. **Shift+Backspace** or **Forward** revisits the view you left. Mouse side buttons also work. Entering another point starts a new branch and clears Forward. Scroll over empty space with no neighbor selected to adjust magnification. R recenters the camera. H gives the scene the full window. In Compare, each observer sees the same destination through its own projection.

The light filaments, shells and glints are generated at render time. Camera angle, observer, point and simulated time affect the surrounding light. These artistic cues are separate from the navigable points, which have name labels.

For a second build while the main window is open, run `cmd.exe /d /c build.cmd preview`. The second executable and its JSON file go in `build\preview`.

## Keyboard navigation

[Complete printable mouse and keyboard table](Controls.html). In Journey press **F1**, then **F12** to open it locally.

Plain keys move and change the view. Shift with navigation keys controls the camera. Ctrl opens tools and manages files. Existing function keys remain available.

| Task | Shortcuts |
| --- | --- |
| Camera in every mode | Shift+arrows to look, Shift+Page Up/Down to zoom, Shift+Home to turn around, End to follow |
| Spaces while cruising | Ctrl+1 through Ctrl+4 to choose a space, Ctrl+[ or Ctrl+] to adjust its influence |
| Dimensions | Ctrl+K cruise, Ctrl+A axis list, Shift+Enter to enter the active source dimension |
| Sources | Ctrl+C or Ctrl+L collections, Ctrl+Shift+P chat prompt, Ctrl+T text import, F7 selected, Ctrl+F evidence, Ctrl+B compare books |
| Observers | O primary, P secondary, C compare, Ctrl+P new perspective, Ctrl+N display name |
| Recording | Ctrl+R start or stop, Ctrl+J journeys |
| Reports | Ctrl+S Story, Ctrl+I Interpret |
| Sharing | Ctrl+E export, Ctrl+O import |
| Display | Ctrl+Space drift, Ctrl+D generated backgrounds, Ctrl+G original links |


Press **V** for the shortcut guide on laptops. Select a point with Left or Right. Tap Up or Page Up five times to fly inside, or hold the key to finish one passage. Down or Page Down reverses it. When the center is selected, the same keys adjust magnification. Enter jumps directly to the selected point. Escape cancels an approach.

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

1. Begin at your own point. Click Drawing to inspect it and click again to enter.
2. Follow AI → Mirror → your starting point. Backspace retraces your visits, even around a cycle.
3. From your starting point follow Memory → Echo → World. Choose Atlas in the top menu, enable Compare and select Echo on the right. Press Space. Both panels share one clock, camera and point of focus.
4. Drag Physical all the way left. Its points and 25 coordinates disappear from the projection. If the focus disappears the view moves to a visible neighbor or another visible point. At least one space stays active.
5. Click Informational. Rotate the view and watch Association, Abstraction, Relevance and Certainty change direction on the compass. Home restores the starting view.

| Input | Action |
| --- | --- |
| Click, then click again or press Enter | Inspect, then enter a point |
| Left and right arrows | Select nearby points, including ones outside the viewport |
| Left or right drag and scroll wheel | Rotate, zoom or travel through a point |
| W / S, A / D, Q / E | Move forward / back, left / right, down / up |
| R, Backspace, Home | Recenter, go back, start over |
| Tab or click a space title | Switch the active coordinate frame |
| C, H, F1 | Compare, hide panels, open help |
| Space, timeline, speed button | Play or pause, scrub, cycle forward / fast / reverse |
| Bookmarks | Save or restore up to eight local views |

## How the model works

In the map, the active point sits at the origin. Strong curves lead to its outgoing neighbors. Fainter curves connect related neighbors. Fading tails sample earlier positions in the repeating simulation. Axis bars show the selected point's original values. W and U are oblique directions. Inside a point, link order establishes a spread of directions around the observer. Weighted coordinate differences shift each direction. Relative distances are compressed for legibility, so screen distance is only a visual cue.

Edit universe.json and rebuild to change the demo. Each node has a unique name, a group from 0 to 3, a note, an inside interpretation, outgoing links by name and 100 hexadecimal digits in coords. Each digit represents one value from 0 to 15. Observer gains follow the same order.

| Space | Page | X | Y | Z | W | U |
| --- | --- | --- | --- | --- | --- | --- |
| Physical | 1 | Position | Extension | Depth | Time | Scale |
| Physical | 2 | Mass | Density | Texture | Friction | Rigidity |
| Physical | 3 | Velocity | Force | Energy | Momentum | Spin |
| Physical | 4 | Heat | Light | Opacity | Contrast | Hue |
| Physical | 5 | Distance | Curvature | Symmetry | Volume | Boundary |
| Somatic | 1 | Sensation | Intensity | Valence | Persistence | Location |
| Somatic | 2 | Warmth | Pressure | Touch | Vibration | Pain |
| Somatic | 3 | Tension | Release | Balance | Posture | Effort |
| Somatic | 4 | Breath | Pulse | Rhythm | Flow | Fatigue |
| Somatic | 5 | Ease | Comfort | Arousal | Hunger | Stillness |
| Informational | 1 | Association | Abstraction | Relevance | Certainty | Meaning |
| Informational | 2 | Novelty | Entropy | Structure | Detail | Noise |
| Informational | 3 | Context | Similarity | Difference | Affinity | Causality |
| Informational | 4 | Sequence | Frequency | Recency | Duration | Latency |
| Informational | 5 | Evidence | Coherence | Ambiguity | Salience | Fidelity |
| Subjective | 1 | Identity | Intention | Attention | Awareness | Agency |
| Subjective | 2 | Emotion | Trust | Interest | Curiosity | Surprise |
| Subjective | 3 | Memory | Familiarity | Empathy | Belonging | Desire |
| Subjective | 4 | Purpose | Value | Preference | Expectation | Choice |
| Subjective | 5 | Reflection | Insight | Imagination | Continuity | Presence |

The additional demo coordinates are synthetic variations derived from each point's original four values per group. Legacy 16-digit vectors load into the first four slots of each group. Older bookmarks open in map mode on page one.

Each contribution uses the observer gain, the group slider and an emphasis on the active frame. The timeline adds a deterministic cyclic variation to coordinates over 36 seconds at normal speed. The graph, observer weights and motion are illustrative. The built-in simulation runs offline. AI analysis is opt-in through F6. The executable reads its adjacent JSON and stores bookmarks locally in %LOCALAPPDATA%\JourneyInPerspectives\views.txt.

The tests check graph reachability, all 100 projection inputs, full camera turns, observer differences, time variation and periodicity, all 15 nonempty space filters, hidden coordinates, isolated points, partial zoom, cancellation, destination locking, keyboard controls and navigation history.
