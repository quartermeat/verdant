package main

import (
	"archive/tar"
	"bufio"
	"bytes"
	"compress/gzip"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"hash"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const (
	sealInfo         = "BUILD-INFO.json"
	sealContents     = "CONTENTS.sha256"
	sealNotes        = "RELEASE-NOTES.md"
	sealManifestFile = "release-manifest.json"
	sealSums         = "SHA256SUMS"
	sealCarl         = "Verdant/Binaries/carl-player"
)

var sealBinaries = []string{"Verdant/Binaries/Linux/Verdant-Linux-Shipping", sealCarl}

type BuildInfo struct {
	Version     string   `json:"version"`
	Commit      string   `json:"commit"`
	Tag         string   `json:"tag"`
	BuildNumber string   `json:"build_number"`
	Timestamp   string   `json:"timestamp"`
	Target      string   `json:"target"`
	GoVersion   string   `json:"go_version"`
	Dirty       bool     `json:"dirty"`
	BuildFlags  []string `json:"build_flags"`
}

func (i BuildInfo) compact() []byte { b, _ := json.Marshal(i); return b }
func (i BuildInfo) marker() []byte {
	return []byte("VERDANT_BUILD_INFO_B64:" + base64.StdEncoding.EncodeToString(i.compact()) + ":END")
}

type sealDigest struct {
	Name   string `json:"name"`
	SHA256 string `json:"sha256"`
}

type sealManifest struct {
	Build     BuildInfo    `json:"build"`
	Previous  string       `json:"previous_tag"`
	Archive   sealDigest   `json:"archive"`
	Artifacts []sealDigest `json:"artifacts"`
	Binaries  []sealDigest `json:"binaries"`
}

func (m sealManifest) archive() string { return "verdant-" + m.Build.Tag + "-linux-amd64.tar.gz" }

func sealIdentity(root string, i BuildInfo) (sealManifest, error) {
	want, err := buildIdentity(root)
	if err != nil {
		return sealManifest{}, err
	}
	if i.Dirty || i.Version != want.Version || i.Commit != want.Commit || i.Tag != want.Tag || i.Target != "linux/amd64" || i.GoVersion == "" || len(i.BuildFlags) == 0 {
		return sealManifest{}, fmt.Errorf("build metadata incomplete or disagrees with clean source and tag")
	}
	if _, err := time.Parse(time.RFC3339, i.Timestamp); err != nil || !strings.HasSuffix(i.Timestamp, "Z") {
		return sealManifest{}, fmt.Errorf("expected UTC RFC3339 build timestamp")
	}
	// Resolve the comparison in the same isolated repository as the build.
	prev, err := buildOutput(root, "git", "describe", "--abbrev=0", "--match", "v[0-9]*", i.Commit+"^")
	if err != nil {
		return sealManifest{}, fmt.Errorf("find preceding release tag: %w", err)
	}
	return sealManifest{Build: i, Previous: prev}, nil
}

func (m sealManifest) companions() map[string][]byte {
	const repo = "https://github.com/quartermeat/verdant"
	tag, sha := m.Build.Tag, m.Build.Commit
	var notes strings.Builder
	fmt.Fprintf(&notes, "# Verdant %s · Linux x86-64\n\n[Source commit %s](%s/commit/%s) · [Tagged tree](%s/tree/%s) · [Compare the preceding tag %s](%s/compare/%s...%s)\n\n", tag, sha, repo, sha, repo, tag, m.Previous, repo, m.Previous, tag)
	notes.WriteString("Both the game and Carl report build metadata with `--version`. The archive includes `BUILD-INFO.json` and `CONTENTS.sha256`.\n\nDownload all assets to a new directory. Compare the manifest against a trusted copy, then run these commands from that directory.\n\n```sh\n(\nset -e\nsha256sum -c SHA256SUMS\n")
	if len(m.Artifacts) > 1 {
		fmt.Fprintf(&notes, "LC_ALL=C\ncat %s.part[0-9][0-9][0-9] > %s\n", m.Archive.Name, m.Archive.Name)
	}
	fmt.Fprintf(&notes, "echo '%s  %s' | sha256sum -c -\nmkdir verdant\ntar -xzf %s -C verdant\n(cd verdant && sha256sum -c CONTENTS.sha256)\n)\n```\n", m.Archive.SHA256, m.Archive.Name, m.Archive.Name)
	body := []byte(notes.String())
	m.Artifacts = append(m.Artifacts, sealDigest{sealNotes, fmt.Sprintf("%x", sha256.Sum256(body))})
	data, _ := json.MarshalIndent(m, "", "  ")
	data = append(data, '\n')
	var sums strings.Builder
	for _, d := range m.Artifacts {
		fmt.Fprintf(&sums, "%s  %s\n", d.SHA256, d.Name)
	}
	fmt.Fprintf(&sums, "%x  %s\n", sha256.Sum256(data), sealManifestFile)
	return map[string][]byte{sealNotes: body, sealManifestFile: data, sealSums: []byte(sums.String())}
}

func sealSafe(name string) bool {
	return fs.ValidPath(name) && name != "." && !strings.ContainsAny(name, "\\\r\n")
}

// Hash the entire file. Inspect binary markers without executing downloaded code.
func sealHash(src io.Reader, marker []byte) (string, error) {
	sum := sha256.New()
	if len(marker) > 0 {
		if len(marker) > 64<<10 {
			return "", fmt.Errorf("build metadata too large")
		}
		r := bufio.NewReaderSize(io.TeeReader(src, sum), 128<<10)
		for {
			b, err := r.Peek(r.Size())
			if bytes.Contains(b, marker) {
				if _, err := io.Copy(io.Discard, r); err != nil {
					return "", err
				}
				break
			}
			if err != nil {
				return "", fmt.Errorf("missing expected embedded build metadata: %w", err)
			}
			r.Discard(len(b) - len(marker) + 1)
		}
	} else if _, err := io.Copy(sum, src); err != nil {
		return "", err
	}
	return fmt.Sprintf("%x", sum.Sum(nil)), nil
}

func sealRead(out, name string) ([]byte, error) {
	path := filepath.Join(out, name)
	st, err := os.Lstat(path)
	if err != nil {
		return nil, err
	}
	if !st.Mode().IsRegular() || st.Size() > 1<<20 {
		return nil, fmt.Errorf("invalid sidecar %s", name)
	}
	return os.ReadFile(path)
}

// Verify derives the expected manifest and checksums again from the tagged
// checkout and the actual bytes of the published assets.
func Verify(root, out string) error {
	raw, err := sealRead(out, sealManifestFile)
	if err != nil {
		return err
	}
	var given sealManifest
	if err := json.Unmarshal(raw, &given); err != nil {
		return err
	}
	m, err := sealIdentity(root, given.Build)
	if err != nil {
		return err
	}
	n := len(given.Artifacts) - 1 // exclude release notes
	if n < 1 || n > 100 {
		return fmt.Errorf("invalid part count %d", n)
	}
	var streams []io.Reader
	var hashes []hash.Hash
	for index := 0; index < n; index++ {
		name := m.archive()
		if n > 1 {
			name = sealPart(name, index)
		}
		path := filepath.Join(out, name)
		st, err := os.Lstat(path)
		if err != nil {
			return err
		}
		if !st.Mode().IsRegular() || st.Size() <= 0 || st.Size() > sealLimit {
			return fmt.Errorf("invalid part %s", name)
		}
		f, err := os.Open(path)
		if err != nil {
			return err
		}
		defer f.Close()
		h := sha256.New()
		hashes = append(hashes, h)
		streams = append(streams, io.TeeReader(f, h))
		m.Artifacts = append(m.Artifacts, sealDigest{Name: name})
	}
	full := sha256.New()
	source := io.TeeReader(io.MultiReader(streams...), full)
	if err := m.checkArchive(source); err != nil {
		return err
	}
	m.Archive = sealDigest{m.archive(), fmt.Sprintf("%x", full.Sum(nil))}
	for i, h := range hashes {
		m.Artifacts[i].SHA256 = fmt.Sprintf("%x", h.Sum(nil))
	}
	for name, want := range m.companions() {
		have, err := sealRead(out, name)
		if err != nil {
			return err
		}
		if !bytes.Equal(have, want) {
			return fmt.Errorf("%s does not match the verified archive and source", name)
		}
	}
	entries, err := os.ReadDir(out)
	if err != nil {
		return err
	}
	if len(entries) != n+3 {
		return fmt.Errorf("unexpected file in release directory")
	}
	return nil
}

func (m *sealManifest) checkArchive(source io.Reader) error {
	b := bufio.NewReader(source)
	z, err := gzip.NewReader(b)
	if err != nil {
		return err
	}
	defer z.Close()
	z.Multistream(false)
	t := tar.NewReader(z)
	seen := map[string]string{}
	var checks strings.Builder
	for {
		h, err := t.Next()
		if err == io.EOF {
			break
		}
		if err != nil {
			return err
		}
		name := h.Name
		if !sealSafe(name) || seen[name] != "" || seen[sealContents] != "" || h.Typeflag != tar.TypeReg || h.Mode & ^int64(0777) != 0 || len(seen) >= 10000 || len(name) > 4096 {
			return fmt.Errorf("invalid or duplicate archive entry %q", name)
		}
		if name == sealInfo || name == sealContents {
			want := m.Build.pretty()
			if name == sealContents {
				want = []byte(checks.String())
			}
			if h.Size != int64(len(want)) {
				return fmt.Errorf("%s size mismatch", name)
			}
			got, err := io.ReadAll(t)
			if err != nil {
				return err
			}
			if !bytes.Equal(got, want) {
				return fmt.Errorf("%s mismatch", name)
			}
			if name == sealContents {
				seen[name] = "ok"
				continue
			}
			tHash := sha256.Sum256(got)
			seen[name] = fmt.Sprintf("%x", tHash)
		} else {
			var marker []byte
			for _, exe := range sealBinaries {
				if name == exe {
					if h.Mode&0111 == 0 {
						return fmt.Errorf("missing executable bit on %s", name)
					}
					marker = m.Build.marker()
				}
			}
			sha, err := sealHash(t, marker)
			if err != nil {
				return fmt.Errorf("%s: %w", name, err)
			}
			seen[name] = sha
		}
		fmt.Fprintf(&checks, "%s  %s\n", seen[name], name)
	}
	if n, err := io.CopyN(io.Discard, z, 1); n != 0 || err != io.EOF {
		return fmt.Errorf("invalid gzip footer or trailing tar data")
	}
	if _, err = b.ReadByte(); err != io.EOF {
		return fmt.Errorf("unexpected trailing archive data")
	}
	if seen[sealInfo] == "" || seen[sealContents] == "" {
		return fmt.Errorf("missing metadata or content checksums")
	}
	for _, name := range sealBinaries {
		if seen[name] == "" {
			return fmt.Errorf("missing %s", name)
		}
		m.Binaries = append(m.Binaries, sealDigest{name, seen[name]})
	}
	return nil
}
