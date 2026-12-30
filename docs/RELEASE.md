# Verdant Linux release checks

A release archive comes from one clean, tagged commit. The game and its Go companion carry the same identity. The original v0.16.0 personal preview predates this process. Do not assign it the later commit's identity.

## Identify a download

Open `BUILD-INFO.json` at the root of the archive. For trusted, unpacked files on Linux, run these commands from the package root.

```sh
./Verdant/Binaries/Linux/Verdant-Linux-Shipping --version
LD_LIBRARY_PATH="$PWD/Verdant/Offline/lib" ./Verdant/Binaries/carl-player --version
```

Both commands print JSON. Check the version, full commit, tag, UTC timestamp, build number, target, Go version and build flags. A release must have `dirty` set to false. An empty build number means the builder supplied none.

To read a file without running it, including on a machine without the game's libraries, use the embedded marker. Replace the path with either executable.

```sh
LC_ALL=C grep -aoE 'VERDANT_BUILD_INFO_B64:[A-Za-z0-9+/=]+:END' ./Verdant/Binaries/carl-player |
  cut -d: -f2 | base64 --decode
```

## Verify integrity

Obtain the release manifest and checksums from a trusted release source. Compare the SHA-256 of a standalone executable with its entry in the manifest. For the complete download, keep the assets together and run the following before extracting or launching the game.

```sh
sha256sum -c SHA256SUMS
```

The offline package exceeds [GitHub’s per-file limit](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases). For a split release, verify every numbered part before following the reassembly command in the release notes. Check the reassembled archive against its full digest in `release-manifest.json`. A single numbered part is a fragment of one archive.

An embedded identity tells you which commit a binary claims. A trusted external digest lets you check its bytes. A replaced executable can carry a copied marker, and an attacker who replaces a whole download can replace its checksum files too. Never treat a checksum stored only inside an untrusted archive as proof of origin.

## Prepare a private candidate

Use a clean checkout on Linux amd64. Check `git status --short` including untracked files, and confirm the annotated tag resolves to HEAD. The version in VERSION and the game configuration must agree. Install the engine and prepare local dependencies as described in [offline packaging](../Tools/offline-README.md). Keep the dependency store, work area and release output outside the checkout. Reserve space for the cooked game, model, staging tree and archive.

With the shell variables below set to the paths of reviewed dependencies, run from the repository root.

```sh
go run ./Tools/release build --out "$OUTPUT" --ue-root "$UE_ROOT" \
  --models "$MODELS" --model gpt-oss:20b --voice "$VOICE" \
  --whisper "$WHISPER" --voxtype "$VOXTYPE" --ollama "$OLLAMA" \
  --ollama-lib "$OLLAMA_LIB" --notices "$NOTICES"
go run ./Tools/release verify --out "$OUTPUT"
```

For numbered builds add `--build-number NUMBER`. Never relabel an earlier binary after a commit. Use a fresh output directory. The standalone offline staging command is for development and does not seal a release.

## Before publishing

1. Run the verification command again on the exact candidate using a clean checkout at its tag. Stop on any mismatch. Changing release assets after this check invalidates the result.
2. Check the GitHub notes against the intended repository, full source commit, tagged tree and previous release. For the first release label the prior local tag as a baseline. Confirm the source commit and both comparison endpoints are accessible on GitHub before sharing links.
3. Confirm redistribution rights for every bundled dependency and the engine. Review notices and license obligations. Keep private previews local.
4. Publication requires separate authorization. Upload only verified files. Use the generated notes for the release body. After publication compare fresh downloads against the original trusted manifest.
