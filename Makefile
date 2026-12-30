# Verdant. The engine lives outside the repo; override UE_ROOT if it moves.
UE_ROOT ?= $(HOME)/.local/opt/UE_5.9
PROJECT := $(CURDIR)/Verdant.uproject
BIN := $(UE_ROOT)/Engine/Binaries/Linux

.PHONY: check build carl voice assets run hospital editor
check:
	@python3 -m json.tool World/planet.json >/dev/null && python3 -m json.tool World/bosses.json >/dev/null && python3 -m json.tool World/hospital.json >/dev/null && python3 -m json.tool Verdant.uproject >/dev/null
	@python3 -c "import ast; ast.parse(open('Tools/make_assets.py').read())"

build: check
	bash "$(UE_ROOT)/Engine/Build/BatchFiles/Linux/Build.sh" VerdantEditor Linux Development -Project="$(PROJECT)" -WaitMutex -NoUBA

carl:
	cd Carl && go vet . && go build -o ../Binaries/carl-player .
	go build -o Binaries/builders ./Tools/builders

# Carl's speaking voice: "joe" for Piper, CC0. It runs offline, on the processor.
VOICE := https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-piper-en_US-joe-medium.tar.bz2
VOICE_SUM := 261b903a1fb2ce621e2b5b14233cd41223c3b9f9590f896c11daee4df22d9bd3
voice:
	@test -f Voice/tokens.txt || { mkdir -p Voice && curl -fL -o Voice/voice.tar.bz2 $(VOICE) && echo "$(VOICE_SUM)  Voice/voice.tar.bz2" | sha256sum -c && tar xjf Voice/voice.tar.bz2 -C Voice --strip-components=1 && rm Voice/voice.tar.bz2; }

assets: build
	"$(BIN)/UnrealEditor-Cmd" "$(PROJECT)" -run=pythonscript -script="$(CURDIR)/Tools/make_assets.py" -unattended -nosplash -AllowCommandletRendering -RenderOffscreen

# Full quality ran out of memory with 2 GB of graphics memory free, so run lighter when little is free.
# IBus passes every key through a queue of its own, which loses and delays them, so the game stays out of it.
# SDL asks the desktop to stop compositing for games, which blacks out every transparent window. 0 turns that off.
GAME := XMODIFIERS=@im=none SDL_IM_MODULE=none SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR=0 "$(BIN)/UnrealEditor" "$(PROJECT)" -game -windowed -ResX=1718 -ResY=696 -NoSplash
LIGHT := -noraytracing -dpcvars="r.RayTracing.Enable=0,r.Lumen.HardwareRayTracing=0,r.DynamicGlobalIlluminationMethod=0,r.ReflectionMethod=2,r.Shadow.Virtual.Enable=0,r.VolumetricFog=0,r.Streaming.PoolSize=200,sg.ShadowQuality=1,sg.EffectsQuality=1,sg.PostProcessQuality=1,r.ScreenPercentage=70"
# Until the renderer's GPU is known, use the least free memory across all GPUs.
# A missing or unreadable GPU query also chooses light mode.
LOW_MEMORY = $(shell nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits 2>/dev/null | awk '/^[[:space:]]*[0-9]+[[:space:]]*$$/ { if (!seen || $$1 < min) min = $$1; seen = 1 } END { if (!seen || min < 8000) print 1 }')
# Carl's mind joins when the game answers and leaves when it closes. It needs his model to be loaded already.
run: build carl voice
	mkdir -p Saved/Logs; Binaries/carl-player >Saved/Logs/carl.log 2>&1 &
	$(GAME) $(if $(LOW_MEMORY),$(LIGHT))

# The whole game, from the hospital on, with a save of its own. VISIT=-fresh starts another visit.
hospital: build carl voice
	go build -o Binaries/bedside ./Tools/bedside
	Binaries/bedside $(VISIT)

editor: build
	"$(BIN)/UnrealEditor" "$(PROJECT)"
