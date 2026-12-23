# Changelog

All notable changes to FlashView are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- An optional file-manager preview service, installed by default, that answers
  the space-bar preview of GNOME Files with a borderless image and video
  overlay; arrow keys move the selection in the file manager so the preview
  follows the order it displays. It degrades to the plain viewer when it is
  built out (`FLASHVIEW_ENABLE_PREVIEWER=OFF`, `install.sh --no-previewer`),
  when Qt DBus or a session bus is missing, or when another previewer already
  owns the service name.
- `Delete` removes the current file by moving it to the trash, with an optional
  confirmation prompt that is off by default and a remappable shortcut.
- A pinned browsing order, selectable by name, modified time, created time, file
  size or file type, ascending or descending, from Settings or the View menu, so
  the viewer, the thumbnail bar and wheel paging always follow the same sequence.
- Auto, Smooth and Nearest Neighbor scaling modes, including lightweight
  pixel-art detection and deferred background resampling for static images.
- Runtime image-format discovery, content/MIME probing and startup warnings for
  missing modern image formats or common video codecs.
- Progressive background thumbnail decoding for responsive large-folder browsing.
- Background neighbour preloading with metadata-aware image cache keys.
- Natural filename sorting, including numeric segments such as `image2` and
  `image10`.
- Live folder and current-file monitoring for additions, removals and replacements.
- Clear empty-folder, unsupported-file and image-decoding error states.
- Remembered video volume and mute state.
- Shortcut conflict detection and a restore-defaults action in Settings.
- Reproducible dark, light and menu documentation screenshots.
- English and Simplified Chinese documentation.
- Qt regression coverage for media recognition, image errors, wheel zoom,
  thumbnails, directory updates and toolbar geometry.

### Changed

- Separated product characteristics (lightweight, fast, beautiful and
  compatible) from user-facing features such as Quick Look, adaptive scaling,
  sorting, wheel paging/zoom, thumbnails and image caching.
- Simplified the README quick-start path to two commands, while keeping complete
  build, deployment and development instructions for maintainers below it.
- Reworked the English and Chinese introductions into user-first product copy,
  then aligned the technical format, dependency, test and deployment sections.
- Reorganized both READMEs around setup, viewing, format support and development;
  each now includes matching English or Chinese screenshots in both themes.
- Embedded application translations in the screenshot test and added visible
  language checks for reproducible bilingual main-window and menu captures.
- Kept zoom interaction realtime while debouncing high-quality resampling;
  bounded output size and generation checks prevent memory spikes and stale
  background results during rapid zooming or paging.
- Media file discovery now follows the decoders available at runtime instead
  of relying solely on a hard-coded extension list.
- Reworked the toolbar and menu artwork into one consistent rounded-stroke icon
  system.
- Balanced toolbar controls vertically and reduced excessive toolbar height.
- Harmonized menu icon size, row padding and icon-to-text proportions.
- Added distinct Open File and Open Folder actions and icons to the toolbar.
- Made the thumbnail-bar action momentary instead of displaying persistent
  checked state.
- Replaced ambiguous Fit Window, Fullscreen and Thumbnail Bar symbols with
  purpose-specific icons.
- Made fullscreen hide chrome cleanly and restore the previous maximized state.
- Improved the empty-state illustration and HiDPI icon rendering.
- Added `--version`, an embedded application icon and desktop-file association.

### Fixed

- Resized images are drawn on whole device pixels at every display scale,
  rotation and scroll position, instead of being blurred by a second
  interpolation. Moving to a display with another scale renders them again.
- Quick Look opens on the screen with the mouse pointer, where the file was
  clicked, instead of an unrelated one. It stays on its screen while open.
- Quick Look and Fit to Window use the full view. A hidden 2 px margin shrank
  images that already fit to about 99%, which made text blurry.
- Images above 24 megapixels receive high-quality downscaling instead of
  showing jagged edges and broken thin lines.
- SVG drawings are rendered again for the current zoom, up to 16 megapixels,
  and are no longer mistaken for pixel art.
- Shortcuts keep working in fullscreen; hiding the menu bar and toolbar used to
  disable the arrow keys, zoom, Delete and F11. `T` temporarily shows the
  thumbnail bar there without changing the saved preference.
- Closing the window after playing a video no longer crashes on Qt 6.2.
- The default zoom shortcuts (`Ctrl++`, `Ctrl+-`) and `Ctrl+,` for Settings now
  work. Invalid zoom shortcuts saved by earlier versions are repaired.
- Images above 32 megapixels open instead of being rejected by Qt's default
  128 MB limit; the new limit is 1 GB.
- Clicking the image, a thumbnail or a video control no longer captures
  PageUp, PageDown, Home, End or Space.
- Folder changes and deletions keep existing thumbnails instead of decoding
  the whole folder again.
- TypeScript, Qt Linguist and Ogg audio files are no longer listed as videos.
- Settings rejects shortcuts already used by fixed actions, applies the new
  theme's background when the theme changes, and restores the system language
  as the default.
- Opening a hidden file explicitly now selects that file. An unavailable
  target preserves the previous folder and selection, and Delete rechecks the
  selected file if it changes while the confirmation dialog is open.
- Delete regression tests use a private desktop trash and verify that a
  previously trashed file with the same name can still be restored.
- Quick Look keeps a dragged preview on screen as media dimensions change,
  restores its preferred position when space allows, and starts the next
  session centered. Closing through the window manager now updates D-Bus
  visibility and the idle timer.
- Animated images pause when hidden and resume when shown again.
- D-Bus activation uses the final installation prefix, including staged
  packages. Disabling or uninstalling the previewer removes FlashView's
  service file and preserves other installed preview providers.
- Prevented Fit Window from upscaling low-resolution images above 100%; large
  images are still reduced to fit and explicit zoom can still enlarge them.
- Fixed animated GIF files being displayed as a static first frame.
- Fixed wheel-zoom mode stopping after the image became scrollable.
- Fixed video audio continuing after switching to an image.
- Fixed Space restarting a video instead of pausing and resuming it.
- Fixed stale images remaining visible after a decode failure or empty-folder
  transition.
- Fixed stale pixmaps after an image was replaced in place, including Linux
  sync tools that preserve both file size and modification time.
- Fixed corrupt or unreadable files silently leaving inconsistent status data.
- Fixed fullscreen cursor and saved-toolbar state restoration.
- Fixed toolbar buttons being laid out with 10 px above and clipped below the
  toolbar; upper and lower spacing is now symmetric.
- Fixed toolbar tooltips not updating after shortcut changes.
- Fixed dependency installation omitting the Qt SVG and extended image-format
  plugins required by documented media formats.
