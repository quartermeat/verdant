package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func buildFixture(t *testing.T) (string, func(...string) string) {
	t.Helper()
	root := t.TempDir()
	git := func(args ...string) string {
		t.Helper()
		out, err := buildOutput(root, "git", args...)
		if err != nil {
			t.Fatal(err)
		}
		return out
	}
	git("init", "-q")
	git("config", "user.name", "Test")
	git("config", "user.email", "test@example.invalid")
	if err := os.WriteFile(filepath.Join(root, "VERSION"), []byte("1.2.3\n"), 0600); err != nil {
		t.Fatal(err)
	}
	git("add", "VERSION")
	git("commit", "-qm", "fixture")
	return root, git
}

func TestBuildIdentity(t *testing.T) {
	root, git := buildFixture(t)
	reject := func() {
		t.Helper()
		if value, err := buildIdentity(root); err == nil {
			t.Fatalf("unexpected identity: %+v", value)
		}
	}
	reject()
	git("tag", "v1.2.3")
	reject()
	git("tag", "-d", "v1.2.3")
	git("tag", "-a", "v1.2.3", "-m", "test")
	info, err := buildIdentity(root)
	if err != nil || info.Commit != git("rev-parse", "HEAD") || info.Tag != "v1.2.3" || info.Version != "1.2.3" || info.Dirty {
		t.Fatalf("wrong identity %+v %v", info, err)
	}
	// Ignored artifacts cannot leak into a fresh clone.
	if err := os.WriteFile(filepath.Join(root, ".git", "info", "exclude"), []byte("ignored\n"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(root, "ignored"), nil, 0600); err != nil {
		t.Fatal(err)
	}
	clone := filepath.Join(t.TempDir(), "clone")
	git("clone", "--quiet", "--local", "--no-hardlinks", "--no-checkout", "--", root, clone)
	if _, err := buildOutput(clone, "git", "checkout", "--quiet", "--detach", info.Commit); err != nil {
		t.Fatal(err)
	}
	if err := confirmIdentity(clone, info); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(filepath.Join(clone, "ignored")); !os.IsNotExist(err) {
		t.Fatal("unexpected ignored input")
	}
	if err := os.WriteFile(filepath.Join(root, "extra"), nil, 0600); err != nil {
		t.Fatal(err)
	}
	reject()
	git("add", "extra")
	reject()
	git("commit", "-qm", "mismatch")
	reject()
	git("checkout", "-q", "--detach", info.Commit)
	if err := os.WriteFile(filepath.Join(root, "VERSION"), []byte("2.0.0\n"), 0600); err != nil {
		t.Fatal(err)
	}
	reject()
}

func TestBuildBoundaries(t *testing.T) {
	root, git := buildFixture(t)
	git("tag", "-a", "v1.2.3", "-m", "test")
	opt := buildOptions{root: root, out: filepath.Join(root, "archive")}
	if err := buildRelease(opt); err == nil || !strings.Contains(err.Error(), "outside") {
		t.Fatalf("in-tree output: %v", err)
	}
	opt.out = t.TempDir()
	if err := buildRelease(opt); err == nil || !strings.Contains(err.Error(), "new") {
		t.Fatalf("existing output: %v", err)
	}
	for _, flag := range []string{"--carl", "--cooked", "--build-number=bad\nnumber"} {
		if err := releaseCommand([]string{"build", "--out", opt.out, flag}); err == nil {
			t.Fatal(flag)
		}
	}
	t.Setenv("BUILD_NUMBER", "")
	t.Setenv("GITHUB_RUN_NUMBER", "71")
	if firstBuildNumber() != "71" {
		t.Fatal("missing run number")
	}
	t.Setenv("BUILD_NUMBER", "72")
	if firstBuildNumber() != "72" {
		t.Fatal("missing build number")
	}
}

func TestBuildCleanup(t *testing.T) {
	scratch := t.TempDir()
	d := filepath.Join(scratch, "lib")
	if err := os.Mkdir(d, 0700); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(d, "lib.so"), nil, 0400); err != nil {
		t.Fatal(err)
	}
	if err := os.Chmod(d, 0555); err != nil {
		t.Fatal(err)
	}
	if err := buildCleanup(scratch); err != nil {
		t.Fatal(err)
	}
	if _, err := os.Stat(scratch); !os.IsNotExist(err) {
		t.Fatal("scratch left behind")
	}
}
