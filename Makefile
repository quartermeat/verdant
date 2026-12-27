# Verdant. The engine lives outside the repo; override UE_ROOT if it moves.
UE_ROOT ?= $(HOME)/.local/opt/UE_5.9
PROJECT := $(CURDIR)/Verdant.uproject
BIN := $(UE_ROOT)/Engine/Binaries/Linux

.PHONY: check build assets run editor
check:
	@python3 -m json.tool World/planet.json >/dev/null && python3 -m json.tool Verdant.uproject >/dev/null
	@python3 -c "import ast; ast.parse(open('Tools/make_assets.py').read())"

build: check
	bash "$(UE_ROOT)/Engine/Build/BatchFiles/Linux/Build.sh" VerdantEditor Linux Development -Project="$(PROJECT)" -WaitMutex -NoUBA

assets: build
	"$(BIN)/UnrealEditor-Cmd" "$(PROJECT)" -run=pythonscript -script="$(CURDIR)/Tools/make_assets.py" -unattended -nosplash -AllowCommandletRendering -RenderOffscreen

# Full quality ran out of memory with 2 GB of graphics memory free, so run lighter when little is free.
GAME := "$(BIN)/UnrealEditor" "$(PROJECT)" -game -windowed -ResX=1280 -ResY=720 -NoSplash
LIGHT := -noraytracing -dpcvars="r.RayTracing.Enable=0,r.Lumen.HardwareRayTracing=0,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2,r.Shadow.Virtual.Enable=0,r.VolumetricFog=0,r.Streaming.PoolSize=200,sg.ShadowQuality=1,sg.EffectsQuality=1,sg.PostProcessQuality=1,r.ScreenPercentage=70"
FREE = $(shell nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1)
run: build
	$(GAME) $(if $(filter 1,$(shell test $(FREE) -lt 8000 && echo 1)),$(LIGHT))

editor: build
	"$(BIN)/UnrealEditor" "$(PROJECT)"
