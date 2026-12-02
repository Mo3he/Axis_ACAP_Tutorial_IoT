# Contributing

Corrections, clearer explanations and new lessons for the IoT track are all welcome. Lessons that apply to every ACAP belong in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials) instead. If a step didn't work for you, an issue with your camera model, AXIS OS version, operating system and runtime (Docker or Podman) helps the most.

## Lesson layout

Every lesson is a folder under `lessons/` named `NN-short-name`:

```text
lessons/05-example/
├── README.md     the lesson text, with front matter (title, summary, time, needs, code)
├── build.sh      copied unchanged from another lesson
├── Dockerfile    builds the app from this folder (see an existing lesson)
├── app/          manifest.json, LICENSE, Makefile, C code, html/
└── images/       WebP images only
```

Every lesson must build from its own folder, so it can be copied out as a starting point. `build-all.sh` fails if a lesson's `build.sh` differs from the others.

Each README follows the same sections, in this order: *What you'll learn*, *The idea*, *Build, install and run*, *What you should see*, *How the code works*, *Try it yourself*, *If something goes wrong*, *Next*. Show real log output from a camera, not invented output.

## Writing style

- Short sentences, active voice, second person ("you").
- American spelling, sentence-case headings, no em dashes.
- `AXIS OS` for the operating system, `->` for menu paths (**System -> Events**).
- Every code block has a language. Explain each new API the first time it appears.
- Callouts use GitHub syntax (`> [!NOTE]`, `> [!TIP]`, `> [!WARNING]`, `> [!IMPORTANT]`).
- OS or runtime specific steps go in tabs: `<!-- tabs:os -->`, then a `### Windows` / `### macOS` / `### Linux` heading per tab, then `<!-- /tabs -->`.
- Folder layouts use a fenced block with the language `tree`: the usual box-drawing tree, four characters per level, names ending in `/` are folders, and a description after two or more spaces. Start a description with `(built)` for output the build creates. The site draws it with icons; GitHub shows the text.
- Diagrams, including who-talks-to-whom flows, are SVG boxes and arrows (see *Images*), never sequence charts.
- When a lesson uses a helper script (`build.sh`, `cam.sh`, `train.sh`), explain what it does and how, and show the commands to do the same without it.

## App conventions

- `appName` is `iot_<name>` in this repository; `friendlyName` uses letters, digits, spaces, `-` and `_` only (a colon breaks the package file name).
- Manifest schema `2.0.0`, non-root (no `user` field), `compatibleOsVersions` from `12.10.68` to `13`.
- Placeholder vendor details (`"vendor": "Your name"`, `"vendorId": "0000000000"`, `"vendorUrl": "https://example.com"`). `build.sh` replaces them from `VENDOR` and `VENDOR_ID`.
- Apps never listen on a network interface; web APIs listen on `127.0.0.1` behind `reverseProxy`.
- Compile with `-Wall -Wextra -Werror`, and log every failure with the reason.
- MQTT apps take the broker address, login and topic prefix from settings; the password is a setting of type `password`. They publish a retained `<prefix>/status` with a last will, and do everything except Paho's callbacks on the GLib main loop.
- Build JSON with Jansson, never with `printf`.
- Third-party libraries are built in the Dockerfile at a pinned version, linked statically where possible, and their license is added to the package with `acap-build -a`.
- Web servers listen on `127.0.0.1` only, behind `reverseProxy`, and check every value a client sends.

## Images

Diagrams are drawn as SVG (`images/name.svg`) and linked in the Markdown as `images/name.webp`: the site embeds the SVG so it follows the light and dark theme, and `npm run site` renders the WebP copy that GitHub shows. All other images are **WebP only**, cropped to what matters, and never show people, live video or anything private, such as serial numbers. Screenshots of web pages (Home Assistant, the lesson apps' own pages) are taken with Playwright and written as WebP directly.

## Before you open a pull request

```sh
./build-all.sh        # every lesson builds, both architectures
npm run site          # regenerate docs/ and commit it with your change
```

Install and run the lessons you changed on a camera, look at the live view, and update `CHANGELOG.md`. `tools/devtest.sh` runs every lesson on real cameras and checks its log.

## Adding a track

Tracks are listed in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials/blob/main/CONTRIBUTING.md#adding-a-track).
