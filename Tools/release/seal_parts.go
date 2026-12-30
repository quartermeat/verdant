package main

import (
	"crypto/sha256"
	"fmt"
	"hash"
	"io"
	"os"
	"path/filepath"
)

const sealLimit = 1_900_000_000

// Write the gzip stream directly to GitHub-sized parts. Small releases
// revert to their normal archive name on close.
type sealWriter struct {
	out, name   string
	limit, used int64
	file        *os.File
	sum         hash.Hash
	parts       []sealDigest
}

func sealPart(name string, n int) string { return fmt.Sprintf("%s.part%03d", name, n) }

func (s *sealWriter) finishPart() error {
	if s.file == nil {
		return nil
	}
	if err := s.file.Close(); err != nil {
		return err
	}
	s.parts = append(s.parts, sealDigest{filepath.Base(s.file.Name()), fmt.Sprintf("%x", s.sum.Sum(nil))})
	s.file = nil
	return nil
}

func (s *sealWriter) Write(p []byte) (int, error) {
	total := 0
	for len(p) > 0 {
		if s.used == s.limit {
			if err := s.finishPart(); err != nil {
				return total, err
			}
		}
		if s.file == nil {
			name := sealPart(s.name, len(s.parts))
			f, err := os.OpenFile(filepath.Join(s.out, name), os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0644)
			if err != nil {
				return total, err
			}
			s.file, s.sum, s.used = f, sha256.New(), 0
		}
		n, err := io.MultiWriter(s.file, s.sum).Write(p[:min(int64(len(p)), s.limit-s.used)])
		s.used += int64(n)
		total += n
		if err != nil {
			return total, err
		}
		p = p[n:]
	}
	return total, nil
}

func (s *sealWriter) close() error {
	if err := s.finishPart(); err != nil {
		return err
	}
	if len(s.parts) == 1 {
		if err := os.Rename(filepath.Join(s.out, s.parts[0].Name), filepath.Join(s.out, s.name)); err != nil {
			return err
		}
		s.parts[0].Name = s.name
	}
	return nil
}
