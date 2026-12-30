// Command bedside runs the opt-in Linux editor preview without touching the normal profile.
package main

import (
	"bufio"
	"context"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/http/httputil"
	"net/url"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"syscall"
	"time"
)

type options struct {
	headless, fresh bool
	profile         string
}

func main() {
	var o options
	flag.BoolVar(&o.headless, "headless", false, "NullRHI with no sound or desktop input")
	flag.BoolVar(&o.fresh, "fresh", false, "create a new visit instead of resuming")
	flag.StringVar(&o.profile, "profile", "", "absolute private profile directory (default Saved/Bedside/default)")
	flag.Parse()
	if flag.NArg() != 0 || (o.fresh && o.profile != "") {
		flag.Usage()
		os.Exit(2)
	}
	ctx, cancel := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM, syscall.SIGHUP)
	defer cancel()
	if err := run(ctx, o); err != nil && !errors.Is(err, context.Canceled) {
		fmt.Fprintln(os.Stderr, "bedside:", err)
		os.Exit(1)
	}
}

// Directory locks leave existing files alone. Lock both the project and, when
// using a custom directory, the profile shared by possible other checkouts.
func privateDir(path string) (*os.File, error) {
	if !filepath.IsAbs(path) || filepath.Clean(path) != path {
		return nil, fmt.Errorf("expected absolute clean directory: %s", path)
	}
	if err := os.Mkdir(path, 0700); err != nil && !errors.Is(err, os.ErrExist) {
		return nil, err
	}
	resolved, err := filepath.EvalSymlinks(path)
	if err != nil || resolved != path {
		return nil, fmt.Errorf("use a profile without symlinks: %s", path)
	}
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	fi, err := f.Stat()
	if err != nil || !fi.IsDir() || fi.Mode().Perm()&0077 != 0 || fi.Sys().(*syscall.Stat_t).Uid != uint32(os.Getuid()) {
		f.Close()
		return nil, fmt.Errorf("use a private directory you own (0700): %s", path)
	}
	if err := syscall.Flock(int(f.Fd()), syscall.LOCK_EX|syscall.LOCK_NB); err != nil {
		f.Close()
		return nil, fmt.Errorf("another preview may be running, cannot lock %s: %w", path, err)
	}
	return f, nil
}

func loopback() (net.Listener, error) {
	for {
		l, err := net.Listen("tcp4", "127.0.0.1:0")
		if err != nil {
			return nil, err
		}
		port := l.Addr().(*net.TCPAddr).Port
		if port != 8777 && port != 11439 && strconv.Itoa(port) != os.Getenv("VERDANT_MODEL_PORT") {
			return l, nil
		}
		l.Close()
	}
}

// Unreal binds only after the visit. Check the kernel listener against this
// exact child's fds. Even matching log messages are insufficient if another
// game acquired the free port before our game could.
func ownsListener(pid, port int) bool {
	base := fmt.Sprintf("/proc/%d", pid)
	table, err := os.Open(base + "/net/tcp")
	if err != nil {
		return false
	}
	defer table.Close()
	scan := bufio.NewScanner(table)
	suffix := fmt.Sprintf(":%04X", port)
	for scan.Scan() {
		fields := strings.Fields(scan.Text())
		if len(fields) < 10 || fields[3] != "0A" || !strings.HasSuffix(fields[1], suffix) {
			continue
		}
		if fields[1] != "0100007F"+suffix && fields[1] != "00000000"+suffix {
			continue
		}
		files, err := os.ReadDir(base + "/fd")
		if err != nil {
			return false
		}
		for _, f := range files {
			if link, _ := os.Readlink(base + "/fd/" + f.Name()); link == "socket:["+fields[9]+"]" {
				return true
			}
		}
	}
	return false
}

// Keep ownership of Carl's endpoint until he exits. He must never follow
// a reused Unreal port into another game after a crash.
func connect(ctx context.Context, pid int, addr *net.TCPAddr) (*http.Server, net.Listener, error) {
	transport := &http.Transport{DialContext: func(ctx context.Context, network, _ string) (net.Conn, error) {
		conn, err := (&net.Dialer{Timeout: 2 * time.Second}).DialContext(ctx, "tcp4", addr.String())
		if err != nil {
			return nil, err
		}
		if !ownsListener(pid, addr.Port) {
			conn.Close()
			return nil, errors.New("listener does not belong to this game")
		}
		return conn, nil
	}}
	upstream := &url.URL{Scheme: "http", Host: addr.String()}
	client := http.Client{Transport: transport, Timeout: 2 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, upstream.String()+"/state", nil)
	if err != nil {
		return nil, nil, err
	}
	res, err := client.Do(req)
	if err != nil {
		return nil, nil, err
	}
	defer res.Body.Close()
	var state struct {
		Session   string
		Alternate bool `json:"alternate_save"`
	}
	if res.StatusCode != 200 || json.NewDecoder(io.LimitReader(res.Body, 4<<20)).Decode(&state) != nil || state.Session == "" || !state.Alternate {
		return nil, nil, errors.New("game is missing its private session")
	}
	l, err := loopback()
	if err != nil {
		return nil, nil, err
	}
	proxy := httputil.NewSingleHostReverseProxy(upstream)
	proxy.Transport = transport
	srv := &http.Server{Handler: proxy, ReadHeaderTimeout: 3 * time.Second}
	return srv, l, nil
}

type child struct {
	p    *os.Process
	done chan struct{}
	err  error
}

func start(bin, dir, logPath string, env, args []string) (*child, error) {
	f, err := os.OpenFile(logPath, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	cmd := exec.Command(bin, args...)
	cmd.Dir = dir
	cmd.Stdout, cmd.Stderr = f, f
	cmd.Env = append(os.Environ(), env...)
	if err := cmd.Start(); err != nil {
		return nil, err
	}
	c := &child{p: cmd.Process, done: make(chan struct{})}
	go func() { c.err = cmd.Wait(); close(c.done) }()
	return c, nil
}

func (c *child) stop() {
	select {
	case <-c.done:
		return
	default:
	}
	c.p.Signal(syscall.SIGTERM)
	select {
	case <-c.done:
	case <-time.After(6 * time.Second):
		c.p.Kill()
		<-c.done
	}
}

const light = "-dpcvars=r.RayTracing.Enable=0,r.Lumen.HardwareRayTracing=0,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2,r.Shadow.Virtual.Enable=0,r.VolumetricFog=0,r.Streaming.PoolSize=200,sg.ShadowQuality=1,sg.EffectsQuality=1,sg.PostProcessQuality=1,r.ScreenPercentage=70"

// UE flattens application arguments and recognizes some test flags inside paths.
var unsafePath = regexp.MustCompile(`(?i)[^a-z0-9_./+-]|-(fight|cistern|garden|settest|sluice|windtest|lifttest|musictest|belltest|ringtest|approachtest|bedsideprobe|tour)`)

func run(ctx context.Context, o options) error {
	root, err := os.Getwd()
	if err != nil {
		return err
	}
	engine := os.Getenv("UE_ROOT")
	if engine == "" {
		home, err := os.UserHomeDir()
		if err != nil {
			return err
		}
		engine = filepath.Join(home, ".local/opt/UE_5.9")
	}
	editor := filepath.Join(engine, "Engine/Binaries/Linux/UnrealEditor")
	carl := filepath.Join(root, "Binaries/carl-player")
	project := filepath.Join(root, "Verdant.uproject")
	for _, path := range []string{project, filepath.Join(root, "World/hospital.json"), editor, filepath.Join(root, "Binaries/Linux/libUnrealEditor-Verdant.so"), carl} {
		if fi, err := os.Stat(path); err != nil || !fi.Mode().IsRegular() || ((path == editor || path == carl) && fi.Mode().Perm()&0111 == 0) {
			return fmt.Errorf("missing or unusable %s; run from project root after building the preview editor and Carl, check UE_ROOT", path)
		}
	}
	if unsafePath.MatchString(root) || unsafePath.MatchString(o.profile) {
		return errors.New("use simple paths without spaces, special characters or game test flags")
	}
	base := filepath.Join(root, "Saved/Bedside")
	if err := os.MkdirAll(filepath.Dir(base), 0700); err != nil {
		return err
	}
	lock, err := privateDir(base)
	if err != nil {
		return err
	}
	defer lock.Close()
	profile := o.profile
	if o.fresh {
		profile, err = os.MkdirTemp(base, "visit-")
		if err != nil {
			return err
		}
	} else if profile == "" {
		profile = filepath.Join(base, "default")
	}
	profileLock, err := privateDir(profile)
	if err != nil {
		return err
	}
	defer profileLock.Close()
	logs, err := os.MkdirTemp(profile, "run-")
	if err != nil {
		return err
	}
	logFile := filepath.Join(logs, "engine.log")
	slot, err := loopback()
	if err != nil {
		return err
	}
	address := slot.Addr().(*net.TCPAddr)
	port := strconv.Itoa(address.Port)
	fmt.Printf("Profile %s\nLogs %s\nGame %s\n", profile, logs, address)
	env := []string{"XMODIFIERS=@im=none", "SDL_IM_MODULE=none", "SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR=0", "VERDANT_MEMORY=" + filepath.Join(profile, "hospital-memory.json")}
	args := []string{project, "-game", "-Hospital", "-NoSplash", "-NoAnalytics", "-NoCrashDialog", "-Abslog=" + logFile, "-CarlPort=" + port, "-SaveFile=" + filepath.Join(profile, "hospital-progress.json")}
	if o.headless {
		args = append(args, "-nullrhi", "-NoSound", "-unattended")
		env = append(env, "XDG_RUNTIME_DIR="+logs)
	} else {
		args = append(args, "-windowed", "-ResX=1718", "-ResY=696", "-noraytracing", light)
	}
	slot.Close()
	game, err := start(editor, root, filepath.Join(logs, "stdout.log"), append(env, "VERDANT_PORT="+port), args)
	if err != nil {
		return err
	}
	defer game.stop()
	return supervise(ctx, game, address, carl, root, env, logFile)
}

func supervise(ctx context.Context, game *child, addr *net.TCPAddr, carl, root string, env []string, logPath string) error {
	ticker := time.NewTicker(250 * time.Millisecond)
	defer ticker.Stop()
	deadline := time.Now().Add(3 * time.Minute)
	var offset int64
	var entered, awake, listening, left bool
	var pending string
	var mindDone <-chan struct{}
	portLog := fmt.Sprintf("LogCarl: Display: Port %d is open for Carl's mind", addr.Port)
	for {
		select {
		case <-ctx.Done():
			return ctx.Err()
		case <-game.done:
			if game.err != nil {
				return fmt.Errorf("game exited %v, check %s", game.err, logPath)
			}
			if mindDone == nil && !left {
				data, _ := os.ReadFile(logPath)
				if !strings.Contains(string(data), "LogBedside: Display: CREDITS complete") {
					return fmt.Errorf("game closed before Carl started, check %s", logPath)
				}
			}
			return nil
		case <-mindDone:
			return fmt.Errorf("Carl exited early, check %s", filepath.Join(filepath.Dir(logPath), "carl.log"))
		case <-ticker.C:
			if mindDone != nil {
				continue
			}
			if time.Now().After(deadline) {
				return fmt.Errorf("preview startup timed out, check %s", logPath)
			}
			f, err := os.Open(logPath)
			if errors.Is(err, os.ErrNotExist) {
				continue
			}
			if err != nil {
				return err
			}
			data, err := io.ReadAll(io.NewSectionReader(f, offset, 1<<20))
			f.Close()
			if err != nil {
				return err
			}
			offset += int64(len(data))
			pending += string(data)
			for {
				line, rest, ok := strings.Cut(pending, "\n")
				if !ok {
					break
				}
				pending = rest
				if strings.Contains(line, "LogBedside: Display: ENTER visitor") && !entered {
					entered = true
					deadline = time.Now().Add(125 * time.Minute) // 7200s max authored visit, plus transitions.
				}
				if strings.Contains(line, "LogBedside: Display: LEAVE crossed") {
					left = true
				}
				// Escape during the credits starts the visit over.
				if strings.Contains(line, "LogBedside: Display: TITLE") {
					left = false
				}
				if strings.Contains(line, "LogBedside: Display: RESUME Verdant") || strings.Contains(line, "LogBedside: Display: READY Verdant") {
					if !awake {
						deadline = time.Now().Add(30 * time.Second)
					}
					awake = true
				}
				if strings.Contains(line, portLog) {
					listening = true
				}
			}
			if left || !awake || !listening {
				continue
			}
			srv, l, err := connect(ctx, game.p.Pid, addr)
			if err != nil {
				return fmt.Errorf("refusing to attach Carl: %w (check %s)", err, logPath)
			}
			go srv.Serve(l)
			defer srv.Close()
			p := strconv.Itoa(l.Addr().(*net.TCPAddr).Port)
			mind, err := start(carl, root, filepath.Join(filepath.Dir(logPath), "carl.log"), append(env, "VERDANT_PORT="+p), nil)
			if err != nil {
				return err
			}
			defer mind.stop()
			mindDone = mind.done
			fmt.Println("Carl started in the private Verdant session.")
		}
	}
}
