// Command release builds a private Linux package from a clean annotated tag.
// It never uploads assets. Run from the root of the Verdant repository.
package main

import (
	"flag"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
)

func main() {
	if err := releaseCommand(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "release:", err)
		os.Exit(1)
	}
}

type buildOptions struct {
	root, out, ue, number string
	inputs                map[string]string
}

func releaseCommand(args []string) error {
	if len(args) == 0 || (args[0] != "build" && args[0] != "verify") {
		return fmt.Errorf("usage: go run ./Tools/release {build|verify} --out DIR [build options]")
	}
	var opt buildOptions
	root, err := os.Getwd()
	if err != nil {
		return err
	}
	opt.root, err = filepath.EvalSymlinks(root)
	if err != nil {
		return err
	}
	fs := flag.NewFlagSet(args[0], flag.ContinueOnError)
	fs.StringVar(&opt.out, "out", "", "release directory outside the source tree (must be new for build)")
	inputs := map[string]*string{}
	if args[0] == "build" {
		home, err := os.UserHomeDir()
		if err != nil {
			return err
		}
		fs.StringVar(&opt.ue, "ue-root", filepath.Join(home, ".local/opt/UE_5.9"), "Unreal Engine directory")
		fs.StringVar(&opt.number, "build-number", firstBuildNumber(), "optional CI build identifier")
		inputs["model"] = fs.String("model", "gpt-oss:20b", "Ollama model:tag")
		for _, key := range []string{"models", "voice", "voxtype", "whisper", "ollama", "ollama-lib", "notices"} {
			inputs[key] = fs.String(key, "", "required local "+key+" path")
		}
	}
	if err := fs.Parse(args[1:]); err != nil {
		return err
	}
	if opt.out == "" || fs.NArg() != 0 {
		return fmt.Errorf("expected --out DIR and no positional arguments")
	}
	opt.out, err = filepath.Abs(opt.out)
	if err != nil {
		return err
	}
	if args[0] == "verify" {
		return Verify(opt.root, opt.out)
	}
	if !regexp.MustCompile(`^[A-Za-z0-9._-]{0,128}$`).MatchString(opt.number) {
		return fmt.Errorf("invalid build number")
	}
	opt.inputs = make(map[string]string)
	for k, p := range inputs {
		if *p == "" {
			return fmt.Errorf("missing --%s", k)
		}
		if k == "model" {
			if !regexp.MustCompile(`^[a-zA-Z0-9_][\w.-]*:[a-zA-Z0-9_][\w.-]*$`).MatchString(*p) {
				return fmt.Errorf("invalid --model")
			}
			opt.inputs[k] = *p
			continue
		}
		path, err := filepath.Abs(*p)
		if err != nil {
			return err
		}
		if _, err := os.Stat(path); err != nil {
			return err
		}
		opt.inputs[k] = path
	}
	return buildRelease(opt)
}

func firstBuildNumber() string {
	for _, k := range []string{"BUILD_NUMBER", "GITHUB_RUN_NUMBER", "CI_PIPELINE_IID", "CI_PIPELINE_ID", "CI_JOB_ID"} {
		if n := os.Getenv(k); n != "" {
			return n
		}
	}
	return ""
}
