package main

import (
	"archive/tar"
	"bytes"
	"compress/gzip"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Synthetic executables exercise the trusted-stage --version call. A second
// Verify after removing the staging directory must work without executing it.
func sealFixture(t *testing.T) (string, string, BuildInfo) {
	t.Helper()
	root, git := buildFixture(t)
	git("tag", "-a", "v1.2.3", "-m", "previous")
	sealWrite(t, root, "VERSION", []byte("1.2.4\n"))
	git("commit", "-qam", "current")
	git("tag", "-a", "v1.2.4", "-m", "current")
	info, err := buildIdentity(root)
	if err != nil {
		t.Fatal(err)
	}
	info.Timestamp = "2026-12-29T12:00:00Z"
	info.GoVersion = "go1.24.4"
	info.Target = "linux/amd64"
	info.BuildNumber = "123"
	info.BuildFlags = []string{"-trimpath", "-clientconfig=Shipping"}
	stage := t.TempDir()
	for _, exe := range sealBinaries {
		script := "#!/bin/sh\n# " + string(info.marker()) + "\n[ \"$1\" = --version ] || exit 1\ncat <<'EOFJSON'\n" + string(info.compact()) + "\nEOFJSON\n"
		sealWrite(t, stage, exe, []byte(script))
	}
	return root, stage, info
}

func sealWrite(t *testing.T, dir, name string, data []byte) {
	t.Helper()
	path := filepath.Join(dir, name)
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, data, 0700); err != nil {
		t.Fatal(err)
	}
}

func TestSealVerify(t *testing.T) {
	root, stage, info := sealFixture(t)
	t.Setenv("GIT_DIR", filepath.Join(t.TempDir(), "unrelated"))
	out := t.TempDir()
	if err := Seal(root, stage, out, info); err != nil {
		t.Fatal(err)
	}
	if err := os.RemoveAll(stage); err != nil {
		t.Fatal(err)
	}
	if err := Verify(root, out); err != nil {
		t.Fatal(err)
	}
	notes, err := sealRead(out, sealNotes)
	if err != nil {
		t.Fatal(err)
	}
	for _, link := range []string{"/commit/" + info.Commit, "/tree/v1.2.4", "/compare/v1.2.3...v1.2.4"} {
		if !strings.Contains(string(notes), link) {
			t.Errorf("missing %s", link)
		}
	}
	for _, name := range []string{sealNotes, sealSums, sealManifestFile, "verdant-v1.2.4-linux-amd64.tar.gz"} {
		data, err := sealRead(out, name)
		if err != nil {
			t.Fatal(err)
		}
		sealWrite(t, out, name, append(data, 'x'))
		if Verify(root, out) == nil {
			t.Errorf("accepted modified %s", name)
		}
		sealWrite(t, out, name, data)
	}
	sealWrite(t, root, "untracked", nil)
	if Verify(root, out) == nil {
		t.Fatal("accepted dirty checkout")
	}
}

func TestSealParts(t *testing.T) {
	root, stage, info := sealFixture(t)
	out := t.TempDir()
	if err := seal(root, stage, out, info, 1024); err != nil {
		t.Fatal(err)
	}
	var m sealManifest
	raw, err := sealRead(out, sealManifestFile)
	if err != nil {
		t.Fatal(err)
	}
	if err := json.Unmarshal(raw, &m); err != nil {
		t.Fatal(err)
	}
	if len(m.Artifacts) < 3 || len(m.Binaries) != 2 || len(m.Archive.SHA256) != 64 {
		t.Fatalf("incomplete manifest %+v", m)
	}
	if _, err := os.Stat(filepath.Join(out, m.archive())); !os.IsNotExist(err) {
		t.Fatal("unexpected full archive")
	}
	part := m.Artifacts[1].Name
	data, err := sealRead(out, part)
	if err != nil {
		t.Fatal(err)
	}
	data[0] ^= 1
	sealWrite(t, out, part, data)
	if Verify(root, out) == nil {
		t.Fatal("accepted modified part")
	}
	if err := os.Remove(filepath.Join(out, part)); err != nil {
		t.Fatal(err)
	}
	if Verify(root, out) == nil {
		t.Fatal("accepted missing part")
	}
}

func TestSealRejectsMismatch(t *testing.T) {
	root, stage, info := sealFixture(t)
	for _, change := range []func(*BuildInfo){
		func(i *BuildInfo) { i.Commit = strings.Repeat("f", 40) },
		func(i *BuildInfo) { i.Tag = "v1.2.3" },
		func(i *BuildInfo) { i.Dirty = true },
		func(i *BuildInfo) { i.BuildNumber = "456" },
		func(i *BuildInfo) { i.BuildFlags = nil },
	} {
		wrong := info
		change(&wrong)
		if Seal(root, stage, t.TempDir(), wrong) == nil {
			t.Fatalf("accepted %+v", wrong)
		}
	}
	if err := os.Symlink("missing", filepath.Join(stage, "link")); err != nil {
		t.Fatal(err)
	}
	if Seal(root, stage, t.TempDir(), info) == nil {
		t.Fatal("accepted symlink")
	}
	if err := os.Remove(filepath.Join(stage, "link")); err != nil {
		t.Fatal(err)
	}
	sealWrite(t, stage, sealCarl, []byte("#!/bin/sh\n# "+string(info.marker())+"\necho wrong\n"))
	if err := Seal(root, stage, t.TempDir(), info); err == nil || !strings.Contains(err.Error(), "--version") {
		t.Fatalf("expected --version mismatch, got %v", err)
	}
}

func TestVerifyArchivePaths(t *testing.T) {
	for _, name := range []string{"/tmp/foo", "../foo", "foo", "a/../foo", "a\\foo", "a\nfoo"} {
		var buf bytes.Buffer
		z := gzip.NewWriter(&buf)
		w := tar.NewWriter(z)
		for _, entry := range []string{"foo", name} {
			if err := w.WriteHeader(&tar.Header{Name: entry, Typeflag: tar.TypeReg}); err != nil {
				t.Fatal(err)
			}
		}
		if err := w.Close(); err != nil {
			t.Fatal(err)
		}
		if err := z.Close(); err != nil {
			t.Fatal(err)
		}
		if err := new(sealManifest).checkArchive(&buf); err == nil || !strings.Contains(err.Error(), "archive entry") {
			t.Fatalf("%q: %v", name, err)
		}
	}
}

func TestVerifyMarkerCrossesBuffer(t *testing.T) {
	marker := []byte("contiguous-marker")
	data := bytes.Repeat([]byte("a"), (128<<10)-3)
	if _, err := sealHash(bytes.NewReader(append(data, marker...)), marker); err != nil {
		t.Fatal(err)
	}
}
