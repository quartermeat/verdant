package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"syscall"
	"testing"
	"time"
)

func TestMain(m *testing.M) {
	if os.Getenv("BEDSIDE_TEST") != "" {
		switch filepath.Base(os.Args[0]) {
		case "UnrealEditor":
			fakeEditor()
			os.Exit(0)
		case "carl-player":
			fakeCarl()
			os.Exit(0)
		}
	}
	os.Exit(m.Run())
}

func require(ok bool, why string) {
	if !ok {
		panic(why)
	}
}

func fakeEditor() {
	arg := func(prefix string) string {
		for _, a := range os.Args[1:] {
			if strings.HasPrefix(a, prefix) {
				return strings.TrimPrefix(a, prefix)
			}
		}
		panic(prefix)
	}
	port := arg("-CarlPort=")
	require(port != "8777" && port == os.Getenv("VERDANT_PORT"), "game port")
	require(arg("-Hospital") == "" && arg("-nullrhi") == "" && arg("-NoSound") == "" && arg("-unattended") == "", "headless")
	require(os.Getenv("SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR") == "0" && os.Getenv("XMODIFIERS") == "@im=none" && os.Getenv("SDL_IM_MODULE") == "none", "environment")
	save := arg("-SaveFile=")
	require(filepath.Base(save) == "hospital-progress.json" && os.Getenv("VERDANT_MEMORY") == filepath.Join(filepath.Dir(save), "hospital-memory.json"), "profile")
	log, err := os.Create(arg("-Abslog="))
	require(err == nil, "log")
	defer log.Close()
	mode := os.Getenv("BEDSIDE_TEST")
	if mode == "resume" {
		fmt.Fprintln(log, "LogBedside: Display: RESUME Verdant without opening")
	} else {
		fmt.Fprintln(log, "LogBedside: Display: ENTER visitor active")
	}
	if mode == "leave" {
		fmt.Fprintln(log, "LogBedside: Display: LEAVE crossed doorway")
		fmt.Fprintln(log, "LogBedside: Display: CREDITS complete")
		return
	}
	if mode == "escape" {
		fmt.Fprintln(log, "LogBedside: Display: LEAVE crossed doorway")
		fmt.Fprintln(log, "LogBedside: Display: TITLE waits for Start")
	}
	l, err := net.Listen("tcp4", "127.0.0.1:"+port)
	require(err == nil, "listener")
	defer l.Close()
	go http.Serve(l, http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != "/state" {
			http.NotFound(w, r)
			return
		}
		fmt.Fprint(w, `{"session":"bedside","alternate_save":true}`)
	}))
	fmt.Fprintf(log, "LogCarl: Display: Port %s is open for Carl's mind\n", port)
	if mode != "resume" {
		time.Sleep(480 * time.Millisecond)
		_, err = os.Stat("joined")
		require(os.IsNotExist(err), "joined during hospital")
		fmt.Fprintln(log, "LogBedside: Display: READY Verdant HUD and chat enabled")
	}
	for {
		if _, err = os.Stat("joined"); err == nil && mode != "cancel" {
			return
		}
		time.Sleep(20 * time.Millisecond)
	}
}

func fakeCarl() {
	port := os.Getenv("VERDANT_PORT")
	require(port != "" && port != "8777" && os.Getenv("VERDANT_MODEL_PORT") == "32456", "private runtime")
	require(filepath.Base(os.Getenv("VERDANT_MEMORY")) == "hospital-memory.json", "memory")
	r, err := http.Get("http://127.0.0.1:" + port + "/state")
	require(err == nil, "verified proxy")
	b, err := io.ReadAll(r.Body)
	r.Body.Close()
	require(err == nil && strings.Contains(string(b), "bedside"), "session")
	require(os.WriteFile("joined", []byte(fmt.Sprint(os.Getpid())), 0600) == nil, "marker")
	for {
		time.Sleep(time.Second)
	}
}

func fixture(t *testing.T, mode string) string {
	t.Helper()
	root := t.TempDir()
	t.Chdir(root)
	t.Setenv("BEDSIDE_TEST", mode)
	t.Setenv("VERDANT_MODEL_PORT", "32456")
	t.Setenv("UE_ROOT", root)
	self, err := os.Executable()
	if err != nil {
		t.Fatal(err)
	}
	for _, p := range []string{"Engine/Binaries/Linux/UnrealEditor", "Verdant.uproject", "World/hospital.json", "Binaries/Linux/libUnrealEditor-Verdant.so", "Binaries/carl-player"} {
		if err := os.MkdirAll(filepath.Dir(p), 0700); err != nil {
			t.Fatal(err)
		}
		if err := os.Symlink(self, p); err != nil {
			t.Fatal(err)
		}
	}
	return root
}

func TestVisit(t *testing.T) {
	for _, mode := range []string{"stay", "resume", "leave", "escape", "cancel"} {
		t.Run(mode, func(t *testing.T) {
			root := fixture(t, mode)
			ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
			defer cancel()
			if mode == "cancel" {
				go func() {
					for ctx.Err() == nil {
						if _, err := os.Stat(filepath.Join(root, "joined")); err == nil {
							cancel()
							return
						}
						time.Sleep(25 * time.Millisecond)
					}
				}()
			}
			o := options{headless: true}
			if mode == "stay" {
				o.fresh = true
			}
			if mode == "resume" {
				o.profile = filepath.Join(root, "private")
			}
			err := run(ctx, o)
			if mode == "cancel" {
				if !errors.Is(err, context.Canceled) {
					t.Fatalf("cancel: %v", err)
				}
			} else if err != nil {
				t.Fatal(err)
			}
			b, err := os.ReadFile("joined")
			if mode == "leave" {
				if !os.IsNotExist(err) {
					t.Fatal("launched Carl before waking")
				}
				return
			}
			if err != nil {
				t.Fatal(err)
			}
			var pid int
			if _, err = fmt.Sscan(string(b), &pid); err != nil || pid <= 0 {
				t.Fatal("missing fake Carl pid")
			}
			if !errors.Is(syscall.Kill(pid, 0), syscall.ESRCH) {
				t.Fatal("Carl left behind")
			}
			for _, p := range []string{"Saved/progress.json", "Saved/carl-memory.json"} {
				if _, err = os.Stat(p); !os.IsNotExist(err) {
					t.Fatal("default profile touched")
				}
			}
		})
	}
}

func TestRefuseUnrelatedListener(t *testing.T) {
	l, err := loopback()
	if err != nil {
		t.Fatal(err)
	}
	defer l.Close()
	go http.Serve(l, http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		fmt.Fprint(w, `{"session":"unrelated","alternate_save":true}`)
	}))
	if _, _, err := connect(context.Background(), -1, l.Addr().(*net.TCPAddr)); err == nil {
		t.Fatal("unrelated listener accepted")
	}
}

func TestLockAndPaths(t *testing.T) {
	root := fixture(t, "lock")
	lock, err := privateDir(filepath.Join(root, "lock"))
	if err != nil {
		t.Fatal(err)
	}
	defer lock.Close()
	if _, err := privateDir(lock.Name()); err == nil {
		t.Fatal("double lock")
	}
	link := filepath.Join(root, "linked")
	if err := os.Symlink(root, link); err != nil {
		t.Fatal(err)
	}
	if _, err := privateDir(link); err == nil {
		t.Fatal("profile symlink accepted")
	}
	for _, p := range []string{"relative", filepath.Join(root, "bad profile"), filepath.Join(root, "x-FightTest")} {
		if err := run(context.Background(), options{headless: true, profile: p}); err == nil {
			t.Fatal("invalid profile accepted")
		}
	}
}
