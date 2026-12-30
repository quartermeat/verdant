package main

import (
	"archive/tar"
	"bufio"
	"bytes"
	"compress/gzip"
	"context"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"io/fs"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

// Seal operates only on locally built, trusted staging files. Verify never
// executes or extracts archive contents.
func Seal(root, staged, out string, info BuildInfo) error {
	return seal(root, staged, out, info, sealLimit)
}

func seal(root, staged, out string, info BuildInfo, partLimit int64) error {
	m, err := sealIdentity(root, info)
	if err != nil {
		return err
	}
	entries, err := os.ReadDir(out)
	if err != nil {
		return err
	}
	if len(entries) != 0 {
		return fmt.Errorf("release destination must be empty")
	}
	stage, err := filepath.EvalSymlinks(staged)
	if err != nil {
		return err
	}
	stage, err = filepath.Abs(stage)
	if err != nil {
		return err
	}
	dest, err := filepath.EvalSymlinks(out)
	if err != nil {
		return err
	}
	dest, err = filepath.Abs(dest)
	if err != nil {
		return err
	}
	if rel, err := filepath.Rel(stage, dest); err != nil || filepath.IsLocal(rel) {
		return fmt.Errorf("destination must be outside staging")
	}
	for _, name := range sealBinaries {
		sha, err := sealVersion(stage, name, info)
		if err != nil {
			return fmt.Errorf("%s: %w", name, err)
		}
		m.Binaries = append(m.Binaries, sealDigest{name, sha})
	}
	parts := &sealWriter{out: out, name: m.archive(), limit: partLimit}
	defer parts.finishPart()
	sha, err := sealArchive(stage, parts, info)
	if err != nil {
		return err
	}
	if err := parts.close(); err != nil {
		return err
	}
	m.Archive = sealDigest{m.archive(), sha}
	m.Artifacts = parts.parts
	for name, body := range m.companions() {
		if err := os.WriteFile(filepath.Join(out, name), body, 0644); err != nil {
			return err
		}
	}
	return Verify(root, out)
}

func sealVersion(stage, name string, info BuildInfo) (string, error) {
	exe := filepath.Join(stage, name)
	if actual, err := filepath.EvalSymlinks(exe); err != nil || actual != exe {
		return "", fmt.Errorf("missing or symlinked binary")
	}
	f, err := os.Open(exe)
	if err != nil {
		return "", err
	}
	defer f.Close()
	sum, err := sealHash(f, info.marker())
	if err != nil {
		return "", err
	}
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, exe, "--version")
	cmd.Dir = stage
	if name == sealCarl {
		cmd.Env = append(os.Environ(), "LD_LIBRARY_PATH="+filepath.Join(stage, "Verdant/Offline/lib"))
	}
	out, err := cmd.Output()
	if err != nil {
		return "", fmt.Errorf("--version failed: %w", err)
	}
	if !bytes.Equal(bytes.TrimSpace(out), info.compact()) {
		return "", fmt.Errorf("--version disagrees with clean tagged build")
	}
	return sum, nil
}

func sealArchive(stage string, f io.Writer, info BuildInfo) (string, error) {
	sum := sha256.New()
	buf := bufio.NewWriterSize(io.MultiWriter(f, sum), 1<<20)
	z, err := gzip.NewWriterLevel(buf, gzip.NoCompression)
	if err != nil {
		return "", err
	}
	t := tar.NewWriter(z)
	var checks strings.Builder
	add := func(name string, perm int64, size int64, src io.Reader) error {
		if err := t.WriteHeader(&tar.Header{Name: name, Typeflag: tar.TypeReg, Mode: perm, Size: size, Format: tar.FormatPAX}); err != nil {
			return err
		}
		sha, err := sealHash(io.TeeReader(src, t), nil)
		if err != nil {
			return err
		}
		if name != sealContents {
			fmt.Fprintf(&checks, "%s  %s\n", sha, name)
		}
		return nil
	}
	meta := info.pretty()
	if err := add(sealInfo, 0644, int64(len(meta)), bytes.NewReader(meta)); err != nil {
		return "", err
	}
	err = filepath.WalkDir(stage, func(path string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}
		name, err := filepath.Rel(stage, path)
		if err != nil {
			return err
		}
		if !sealSafe(name) || name == sealInfo || name == sealContents {
			return fmt.Errorf("invalid staging path %q", name)
		}
		st, err := d.Info()
		if err != nil {
			return err
		}
		if !st.Mode().IsRegular() {
			return fmt.Errorf("only regular files allowed: %s", name)
		}
		r, err := os.Open(path)
		if err != nil {
			return err
		}
		defer r.Close()
		return add(name, int64(st.Mode().Perm()), st.Size(), r)
	})
	if err != nil {
		return "", err
	}
	if err := add(sealContents, 0644, int64(checks.Len()), strings.NewReader(checks.String())); err != nil {
		return "", err
	}
	for _, finish := range []func() error{t.Close, z.Close, buf.Flush} {
		if err := finish(); err != nil {
			return "", err
		}
	}
	return fmt.Sprintf("%x", sum.Sum(nil)), nil
}

func (i BuildInfo) pretty() []byte {
	b, _ := json.MarshalIndent(i, "", "  ")
	return append(b, '\n')
}
