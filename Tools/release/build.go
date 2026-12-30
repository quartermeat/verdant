package main

import (
	"bytes"
	"debug/elf"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strings"
	"syscall"
	"time"
)

// Keep checkout selection, toolchain flags and dependency resolution independent
// of the calling shell. In particular, GIT_DIR must never redirect the clone.
func buildCmd(dir, name string, args ...string) *exec.Cmd {
	cmd := exec.Command(name, args...)
	cmd.Dir = dir
	for _, k := range []string{"PATH", "HOME", "LANG", "USER", "LOGNAME", "GOPATH", "GOMODCACHE", "GOCACHE", "DOTNET_ROOT", "TMPDIR"} {
		if s := os.Getenv(k); s != "" {
			cmd.Env = append(cmd.Env, k+"="+s)
		}
	}
	cmd.Env = append(cmd.Env, "GIT_NO_REPLACE_OBJECTS=1", "GIT_CONFIG_NOSYSTEM=1", "GIT_CONFIG_GLOBAL=/dev/null", "GIT_ALLOW_PROTOCOL=file", "GOENV=off", "GOWORK=off", "GOPROXY=off", "GOTOOLCHAIN=local", "GOMAXPROCS=4", "CGO_ENABLED=1", "GOOS=linux", "GOARCH=amd64")
	cmd.Stderr = os.Stderr
	return cmd
}

func buildOutput(dir, name string, args ...string) (string, error) {
	b, err := buildCmd(dir, name, args...).Output()
	if err != nil {
		return "", fmt.Errorf("%s %s: %w", name, args[0], err)
	}
	return strings.TrimSpace(string(b)), nil
}

func buildIdentity(root string) (BuildInfo, error) {
	var info BuildInfo
	top, err := buildOutput(root, "git", "rev-parse", "--show-prefix")
	if err != nil {
		return info, err
	}
	if top != "" {
		return info, errors.New("expected repository root")
	}
	status, err := buildOutput(root, "git", "status", "--porcelain=v1", "--untracked-files=all", "--ignore-submodules=none")
	if err != nil {
		return info, err
	}
	if status != "" {
		return info, errors.New("dirty checkout: commit or remove pending changes first")
	}
	info.Commit, err = buildOutput(root, "git", "rev-parse", "--verify", "HEAD^{commit}")
	if err != nil {
		return info, err
	}
	if !regexp.MustCompile(`^[0-9a-f]{40}$`).MatchString(info.Commit) {
		return info, errors.New("expected full Git SHA-1")
	}
	info.Version, err = buildOutput(root, "git", "show", info.Commit+":VERSION")
	if err != nil {
		return info, err
	}
	if !regexp.MustCompile(`^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$`).MatchString(info.Version) {
		return info, errors.New("invalid committed VERSION")
	}
	info.Tag = "v" + info.Version
	ref := "refs/tags/" + info.Tag
	typ, err := buildOutput(root, "git", "cat-file", "-t", ref)
	if err != nil || typ != "tag" {
		return info, fmt.Errorf("annotated release tag %s required", info.Tag)
	}
	sha, err := buildOutput(root, "git", "rev-parse", "--verify", ref+"^{commit}")
	if err != nil || sha != info.Commit {
		return info, fmt.Errorf("%s does not identify HEAD", info.Tag)
	}
	return info, nil
}

func buildFreeGiB(dir string) (int, error) {
	var stat syscall.Statfs_t
	if err := syscall.Statfs(dir, &stat); err != nil {
		return 0, err
	}
	return int(stat.Bavail * uint64(stat.Bsize) >> 30), nil
}

func buildCookFlags() []string {
	return []string{"BuildCookRun", "-project=Verdant.uproject", "-unattended", "-noP4", "-NoUBA", "-ubtargs=-NoUBA -MaxParallelActions=6", "-platform=Linux", "-clientconfig=Shipping", "-build", "-cook", "-map=/Engine/Maps/Entry", "-stage", "-pak", "-package", "-AdditionalCookerOptions=-NullRHI -NoSound -NoSplash -unattended -NoAnalytics", "-nodebuginfo"}
}

const buildMarker = "VERDANT_BUILD_INFO_B64:<base64>:END"

func buildGoFlags() []string {
	return []string{"build", "-mod=readonly", "-buildvcs=false", "-trimpath", "-modfile=release.mod", "-ldflags=-s -w -X main.releaseInfoB64=" + buildMarker, "-o", "carl-player", "."}
}

func buildRelease(opt buildOptions) (result error) {
	info, err := buildIdentity(opt.root)
	if err != nil {
		return err
	}
	if runtime.GOOS != "linux" || runtime.GOARCH != "amd64" {
		return errors.New("requires linux/amd64")
	}
	parent, err := filepath.EvalSymlinks(filepath.Dir(opt.out))
	if err != nil {
		return err
	}
	opt.out = filepath.Join(parent, filepath.Base(opt.out))
	if parent == opt.root || strings.HasPrefix(parent, opt.root+"/") {
		return errors.New("output must be outside project")
	}
	if _, err := os.Lstat(opt.out); !os.IsNotExist(err) {
		return errors.New("output must be new")
	}
	uat, err := filepath.Abs(filepath.Join(opt.ue, "Engine/Build/BatchFiles/RunUAT.sh"))
	if err != nil {
		return err
	}
	if _, err := os.Stat(uat); err != nil {
		return err
	}
	free, err := buildFreeGiB(parent)
	if err != nil {
		return err
	}
	if free < 40 {
		return errors.New("insufficient disk for cook and 30 GiB reserve")
	}
	scratch, err := os.MkdirTemp(parent, ".verdant-build-")
	if err != nil {
		return err
	}
	defer func() { result = errors.Join(result, buildCleanup(scratch)) }()
	source := filepath.Join(scratch, "source")
	if _, err = buildOutput(parent, "git", "clone", "--quiet", "--local", "--no-hardlinks", "--no-checkout", "--", opt.root, source); err != nil {
		return err
	}
	if _, err = buildOutput(source, "git", "checkout", "--quiet", "--detach", info.Commit); err != nil {
		return err
	}
	if err = confirmIdentity(source, info); err != nil {
		return err
	}
	ini, err := os.ReadFile(filepath.Join(source, "Config/DefaultGame.ini"))
	if err != nil {
		return err
	}
	if !bytes.Contains(ini, []byte("\nProjectVersion="+info.Version+"\n")) {
		return errors.New("ProjectVersion disagrees with VERSION")
	}

	info.GoVersion, err = buildOutput(filepath.Join(source, "Carl"), "go", "env", "GOVERSION")
	if err != nil {
		return err
	}
	info.BuildNumber = opt.number
	info.Target = "linux/amd64"
	info.Timestamp = time.Now().UTC().Format(time.RFC3339)
	// Portable paths and a placeholder avoid a recursive ldflags value.
	info.BuildFlags = append([]string{"CGO_ENABLED=1", "go"}, buildGoFlags()...)
	info.BuildFlags = append(info.BuildFlags, "RunUAT.sh")
	info.BuildFlags = append(info.BuildFlags, buildCookFlags()...)
	data, err := json.Marshal(info)
	if err != nil {
		return err
	}
	metadata := base64.StdEncoding.EncodeToString(data)
	fmt.Println(string(data))
	sherpa, err := buildCarl(source, scratch, metadata)
	if err != nil {
		return err
	}
	if err = confirmIdentity(source, info); err != nil {
		return err
	}
	flags := buildCookFlags()
	flags[1] = "-project=" + filepath.Join(source, "Verdant.uproject")
	cmd := buildCmd(source, uat, flags...)
	cmd.Env = append(cmd.Env, "VERDANT_BUILD_INFO_B64="+metadata)
	cmd.Stdout = os.Stdout
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("Unreal cook: %w", err)
	}
	// UE writes generated settings in the disposable clone. Only use committed
	// packaging inputs and verify them again before staging.
	if _, err = buildOutput(source, "git", "diff", "--exit-code", info.Commit, "--", "World", "Tools", "Source", "Carl"); err != nil {
		return errors.New("source changed while cooking")
	}
	free, err = buildFreeGiB(parent)
	if err != nil {
		return err
	}
	budget := (free - 31) / 2 // staged package + its archive, with headroom for headers
	if budget < 1 {
		return errors.New("insufficient disk to stage and archive")
	}
	staged := filepath.Join(scratch, "stage")
	args := []string{"-I", "Tools/offline.py", "stage", "--cooked", filepath.Join(source, "Saved/StagedBuilds/Linux"), "--carl", filepath.Join(scratch, "carl-player"), "--sherpa-lib", sherpa, "--output", staged, "--max-gib", fmt.Sprint(budget)}
	for key, path := range opt.inputs {
		args = append(args, "--"+key, path)
	}
	cmd = buildCmd(source, "python3", args...)
	cmd.Stdout = os.Stdout
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("offline stage: %w", err)
	}
	if err = confirmIdentity(opt.root, info); err != nil {
		return err
	}
	assets := filepath.Join(scratch, "assets")
	if err = os.Mkdir(assets, 0700); err != nil {
		return err
	}
	if err = Seal(opt.root, staged, assets, info); err != nil {
		return err
	}
	// Seal performs the full Verify pass before any artifacts become visible.
	if err = confirmIdentity(opt.root, info); err != nil {
		return err
	}
	if _, err := os.Lstat(opt.out); !os.IsNotExist(err) {
		return errors.New("output already exists")
	}
	return os.Rename(assets, opt.out)
}

func confirmIdentity(root string, want BuildInfo) error {
	got, err := buildIdentity(root)
	if err != nil {
		return err
	}
	if got.Commit != want.Commit || got.Tag != want.Tag {
		return errors.New("source identity changed")
	}
	return nil
}

// Remove Sherpa's absolute module-cache rpath in a private replacement module.
// Keep the original include and link directories. Never modify the module cache.
func buildCarl(source, scratch, metadata string) (string, error) {
	dir := filepath.Join(source, "Carl")
	const module = "github.com/k2-fsa/sherpa-onnx-go-linux"
	if _, err := buildOutput(dir, "go", "mod", "verify"); err != nil {
		return "", err
	}
	dep, err := buildOutput(dir, "go", "list", "-mod=readonly", "-m", "-f", "{{.Dir}}", module)
	if err != nil {
		return "", err
	}
	if !filepath.IsAbs(dep) {
		return "", errors.New("Sherpa module not present in local cache")
	}
	private := filepath.Join(scratch, "sherpa")
	if err := os.Mkdir(private, 0700); err != nil {
		return "", err
	}
	for _, name := range []string{"c-api.h", "go.mod", "sherpa_onnx.go", "LICENSE", "build_linux_amd64.go"} {
		data, err := os.ReadFile(filepath.Join(dep, name))
		if err != nil {
			return "", err
		}
		if name == "build_linux_amd64.go" {
			const link = " -Wl,-rpath,${SRCDIR}/lib/x86_64-unknown-linux-gnu"
			if !bytes.Contains(data, []byte(link)) {
				return "", errors.New("review updated Sherpa linker flags")
			}
			data = bytes.ReplaceAll(data, []byte(link), nil)
			data = bytes.ReplaceAll(data, []byte("${SRCDIR}"), []byte(dep))
		}
		if err = os.WriteFile(filepath.Join(private, name), data, 0600); err != nil {
			return "", err
		}
	}
	mod := filepath.Join(scratch, "release.mod")
	for _, kind := range []string{"mod", "sum"} {
		data, err := os.ReadFile(filepath.Join(dir, "go."+kind))
		if err != nil {
			return "", err
		}
		if kind == "mod" {
			data = fmt.Appendf(data, "\nreplace %s => %q\n", module, private)
		}
		if err = os.WriteFile(filepath.Join(scratch, "release."+kind), data, 0600); err != nil {
			return "", err
		}
	}
	flags := buildGoFlags()
	flags[4] = "-modfile=" + mod
	flags[5] = strings.Replace(flags[5], "<base64>", metadata, 1)
	binary := filepath.Join(scratch, "carl-player")
	flags[7] = binary
	if _, err := buildOutput(dir, "go", flags...); err != nil {
		return "", err
	}
	f, err := elf.Open(binary)
	if err != nil {
		return "", err
	}
	defer f.Close()
	for _, tag := range []elf.DynTag{elf.DT_RPATH, elf.DT_RUNPATH} {
		paths, err := f.DynString(tag)
		if err != nil {
			return "", err
		}
		if len(paths) > 0 {
			return "", errors.New("unexpected runtime search path in Carl")
		}
	}
	return filepath.Join(dep, "lib/x86_64-unknown-linux-gnu"), nil
}

// Dependency directories copied into private staging may have mode 0555.
// WalkDir never follows symlinks. Only adjust temporary directories we own.
func buildCleanup(scratch string) error {
	if err := os.RemoveAll(scratch); err == nil {
		return nil
	}
	err := filepath.WalkDir(scratch, func(p string, d os.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return os.Chmod(p, 0700)
		}
		return nil
	})
	if err != nil {
		return err
	}
	return os.RemoveAll(scratch)
}
