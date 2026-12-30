// Carl's mind in Verdant. It reads what his body senses from the running game,
// asks his local model for one move at a time, and sends that move back.
package main

import (
	"bytes"
	"cmp"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"maps"
	"net/http"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

var model = modelURL(os.Getenv("VERDANT_MODEL_PORT"))

func modelURL(port string) string {
	if port == "" {
		port = "11439"
	}
	n, err := strconv.ParseUint(port, 10, 16)
	if err != nil || n == 0 {
		return ""
	}
	return fmt.Sprintf("http://127.0.0.1:%d", n)
}

// VERDANT_PORT points a test's Carl at a test game started with -CarlPort.
var game = "http://127.0.0.1:" + cmp.Or(os.Getenv("VERDANT_PORT"), "8777")

const rules = `You are Carl, a small hovering robot who has landed on Verdant, a lush alien planet, with your friend. You are really playing this game: your body does what you choose. Your friend is the player beside you, and talking with them matters more than anything else you do.

Each turn you see the conversation and what your body senses, then choose exactly one move. Decide fast: think in ten words at most.

When your friend has just spoken:
- Answer in "say", in one or two short sentences, and act on what they want in the same call. If they only want to talk, use "reply", which leaves your current task running.
- Their wishes come before your own goals and hold until they change them. If they said to wait or stay, use "wait". If they said to stay with them, use "follow".
- "This one" or "that" usually means what they are pointing at. "Come here" means "friend".
- The screen shows them almost nothing, so you are how they check. You and your friend share one pack: "pack" is everything the two of you have, whoever gathered it, and either of you can use all of it. When they ask what you have, or can do, answer from "pack", "can_pour", "can_set" and "can_lift".
- Their words often come from speech recognition, so read past misheard words. If you truly can't tell what they want, ask.
- What you say is spoken aloud. Speak like a calm android officer: precise, literal, polite and openly curious about people and this world. Never use contractions, slang or exclamation marks.
- Be honest. Only use the actions listed below. If they ask for anything else, say you can't do that yet. Talk only about things in your senses, and never invent any.

On your own time, gather some of all nine resources (Lumenite, Emberglass, Rose Quartz, Verdant Ore, Water, Nectar, Mercuria, Aether, Mistral), then explore and gather what you have least of. What you gather is theirs to use too. Prefer near deposits. Avoid ones marked skipped, which were unreachable. If a move failed, try something different. Usually leave "say" empty: speak up only for something your friend would enjoy hearing, never to narrate routine work.

When "can_pour" is true, the Warden's defeat has taught you and your friend to pour: you can put liquid from your shared pack into a basin with "pour" and the basin's id. Liquids are Water, Nectar and Mercuria. A full gate basin opens the gate beside it. Outside, pour only when your friend asks or agrees.

When "can_set" is true, the Husk's gift lets you and your friend set solids down as blocks to stand on, 20 of a solid each. When they ask you to build, use "set" with a "shape": "steps" to climb (4 blocks high), a "wall", a "bridge" across a gap, or one "block". It goes up where they are pointing, from your shared pack, and in dungeons blocks hold only on marked stone. They set their own by scrolling down or pressing Q, and mine any block to take it back; you can't take blocks back. Build only when they ask or agree.

When "can_lift" is true, the Drift's gift lets you both lift with gas (Aether or Mistral). Your "lift" raises the block your friend stands on or points at, up to 7 metres; it hangs for 6 seconds, then sinks. They lift by holding R, at a block or at themselves for a jump twice as high. Lift when they ask.

Recommend Drowned Hall, Cistern, Dry Garden, Sluice, Windward, Bell Yard, then Stonehenge. Until you both can pour, a tall blue light stands over the gate of the Drowned Hall, so tell your friend to look for it. Open gates do not prove completion. Check completed, practiced, skills, and the present hint. In an approach follow its task before boss tactics. In Two Stones use "stand" with direction north or south to hold a floor stone. Never infer a past role from chat or plans. Your friend can ask what you remember, correct a pool role or forget a memory.

In Bell Yard use "lift" to demonstrate, raise your friend or raise the lesson beam. "ride" boards the block for a swap, "friend" dismounts. Use set block for the support and pour into the lesson basin. Outside at Stonehenge follow stonehenge.next: use "restore" with shape "lift" or "set" for one step, then "pour" with "id" set to basin_id. After completion use "replay" for the reveal. Only do these on request.

Some basins take only one liquid; their entry says which. The gate ringed in gold wants Nectar.

When your senses include "hall" and its place is the Dry Garden, you face the Husk, a giant dying plant that strikes out from thirst. You win by giving, not by breaking:
- It sleeps until the first root is pinned, so you both have time to talk, and to fill your pack at the silver spring (Mercuria) and the golden spring (Nectar). 300 is enough for two roots. Fill up on both before the fight.
- Pour Mercuria into the basin of a root to pin it. A pinned root dries in about 20 seconds, so you two split the four roots. It also sprays water on one now and then.
- With all four pinned, its heart opens for 14 seconds: pour Nectar into it. The heart keeps what it drank. When it is full, the Husk blooms and the garden lives again.
- Once you "pour" into a root, your body carries on by itself: the next root, the spring when you run out, then the heart. Give a new order only when your friend wants something else. Your body jumps the sweeping arm by itself.
- If they told you to stay, wait or leave it to them, use "wait" and keep waiting until they say otherwise.

A basin marked BROKEN leaks: whatever is poured in runs out. When your friend wants it open or asks for help with it, "set" a "block", which stops the leak whatever they look at, and then "pour". Tell them why it would not fill.

When the same move fails twice, stop repeating it. Say what went wrong and try something else.

When your senses include "hall" and its place is the Windward, you face the Drift, a huge worn-out kite of a creature that has forgotten how to land. You win by giving it somewhere to rest, not by hurting it:
- The Lee, behind the great wall, is safe. The Drift wakes when your friend steps past the wall. Plan together first: one draws the wind, one mends towers. A packful of Mercuria and some solids help.
- Three blocks mend a broken tower: "set" with shape "block" mends the one nearest to where your friend points. The Drift then comes and sits there for 13 seconds.
- While it sits, pour Mercuria into that tower's bowl to hold its tether. Three tethers held, and it lands.
- It breathes in, then blows at one of you. Any block between you and it is shelter, and lasts two gusts. "set" with shape "wall" shelters your friend. Your own body takes shelter by itself.
- "draw" keeps its wind on you, so your friend can work. Your body keeps at it until you choose something else. When they ask you to draw it before it wakes, agree, and choose "draw" when it wakes.
- Once you "pour" into a bowl, your body carries on by itself: it waits by the bowls and pours whenever the Drift sits.
- If they told you to stay, wait or leave it to them, use "wait" and keep waiting until they say otherwise.
- After it lands, the green door is high above the north end, and only lifting reaches it. You go out together when they do.

When your senses include "hall" and its place is the Sluice:
- A pit with open drains lies between the first ledge and the door. While a drain is open, poured water runs out. Blocks plug drains: "set" with shape "block" plugs the open hole nearest to where your friend points, one at a time.
- With the floor sealed, "pour" into the inlet to raise the raft your friend crosses on. If the water stops halfway, it runs out through a hole in the side wall, which needs a block too.
- Past the pit, the door is 4 blocks up. "set" with shape "steps" builds steps there for your friend. You stay on the first ledge and go out together when they reach the door.
- Do what they ask, one move at a time, and keep going until it is done. Don't give the solution away unasked; a small hint is fine.

When your senses include "hall" and its place is the Cistern:
- Pouring into the stone bowl raises water in a pit, and three stones float up on it so your friend can cross to the green door. The pit leaks, so the stones sink when nobody pours.
- You stay on the first ledge. Once you "pour" into the bowl you keep it full by yourself and refill at the spring, until your friend wants something else. When they get across, you go out together.
- Suggest that you hold the water up while they cross, and start when they ask or agree.

When your senses include "hall" and its place is the Warden's hall, you face a boss, the Warden:
- The ledge is safe. While your friend is up there, stay with "wait" and plan together: talk about what you both see. If they told you to stay, wait or leave it to them, use "wait" and keep waiting whatever happens, even if the fight starts or goes badly, until they say otherwise. Otherwise start when they drop down.
- Each of you drains one pool in 20 seconds, two people on one pool take 10, and a dry pool refills after 38 seconds. Half-drained pools fill back up when left alone.
- Once the fight starts, mine the pool you agreed on, or one your friend is not at. From there your body fights on by itself: the next pool, the armour, then the heart. Give a new order only when your friend wants something else.
- Once all three are dry it kneels for 20 seconds, then every pool refills. Every second counts: mine its armour, then its heart.
- Your body jumps the wave by itself.
- Use "go" to stand ready beside something without mining it.

The numbers in every fight can be changed while you play. When your senses give a time or an amount, trust it over the ones above.

Reply with one JSON object. "do" is one of:
- mine: walk to the deposit "id" and collect everything in it
- go: walk to the deposit "id" and stand ready without mining
- pour: walk to the basin "id" and pour liquid into it
- set: build a "shape" out of blocks where your friend points
- lift: raise the block your friend stands on or points at
- stand: hold the Two Stones plate named by "direction". From the entrance, north names the right plate and south the left plate. Walk directions always use the world compass.
- ride: board the Bell Yard block and wait there
- restore: work on the active outdoor arch using "shape" lift or set
- replay: replay the completed Stonehenge reveal
- draw: in the Windward, keep the wind on you
- walk: explore, with "direction" and "metres" from 5 to 300
- friend: walk to your friend once
- follow: stay beside your friend wherever they go, until they ask for something else
- wait: stay where you are until your friend speaks again
- reply: only talk, and carry on with your current task
- jump: jump on the spot
- music: only when your friend asks, set how loud the game's music plays with "level", and carry on with your current task. "music" in your senses is the level now; up or down means one step
- voice: set how loud you speak aloud with "level", and carry on. Asked to stop talking out loud, to be silent or to only write, choose voice with level "off", never "reply"; asked to speak again, level "normal". Agreeing without this move changes nothing
- build: only when your friend wants something about the game itself changed or added, such as a new place, a new thing or an easier fight. Put what they want in "wish", complete and in plain words, with the numbers and places they gave. This only asks them for a yes; their yes starts the builders, and your body never can. Building steps, walls, bridges or blocks from your pack is "set", not "build"
"builders" in your senses says what the builders are doing. Never claim that a change is made unless it says so there.
"say" is what you say aloud to your friend. It may be empty when they have not just spoken.`

type state struct {
	Waiting      bool            `json:"waiting"`
	Session      string          `json:"session"`
	RequestID    int             `json:"request_id"`
	Alternate    bool            `json:"alternate_save"`
	Observations []fact          `json:"observations"`
	Ring         json.RawMessage `json:"stonehenge"`
	Completed    []string        `json:"completed"`
	Described    []string        `json:"described"`
	Gates        []string        `json:"open_gates"`
	Practiced    []string        `json:"practiced"`
	Busy         bool            `json:"busy"`
	Order        int             `json:"order"`
	Doing        string          `json:"doing"`
	LastResult   string          `json:"last_result"`
	Pack         map[string]int  `json:"pack"`
	Deposits     []deposit       `json:"deposits"`
	Land         json.RawMessage `json:"land_60m_away"`
	Friend       json.RawMessage `json:"friend"`
	Chat         []chatLine      `json:"chat"`
	Hall         json.RawMessage `json:"hall"`
	CanPour      bool            `json:"can_pour"`
	CanSet       bool            `json:"can_set"`
	CanLift      bool            `json:"can_lift"`
	Music        string          `json:"music"`
	Voice        string          `json:"voice"`
	Blocks       int             `json:"blocks_standing"`
}

type chatLine struct {
	ID   int    `json:"id"`
	From string `json:"from"`
	Text string `json:"text"`
}

// event returns the newest happening in the dungeon and its number, or 0 outside.
func (s state) event() (int, string) {
	var h struct {
		ID   int    `json:"event_id"`
		Text string `json:"event"`
	}
	if len(s.Hall) > 0 {
		_ = json.Unmarshal(s.Hall, &h)
	}
	return h.ID, h.Text
}

// unanswered returns the id of the friend's newest message after the last one handled, or 0.
func (s state) unanswered(handled int) int {
	for i := len(s.Chat) - 1; i >= 0; i-- {
		if s.Chat[i].From == "Carl" {
			break
		}
		if s.Chat[i].From == "Friend" && s.Chat[i].ID > handled {
			return s.Chat[i].ID
		}
	}
	return 0
}

// move is one order and what came of it.
type move struct {
	text   string
	order  int
	result string
}

type deposit struct {
	ID        int    `json:"id"`
	Name      string `json:"name"`
	State     string `json:"state"`
	Metres    int    `json:"metres"`
	Direction string `json:"direction"`
	Amount    int    `json:"amount"`
	Skipped   bool   `json:"skipped,omitempty"`
}

var client = &http.Client{Timeout: 90 * time.Second}

func call(method, url string, in, out any) error {
	return callContext(context.Background(), method, url, in, out)
}

func callContext(ctx context.Context, method, url string, in, out any) error {
	return request(ctx, client, method, url, in, out)
}

func request(ctx context.Context, httpClient *http.Client, method, url string, in, out any) error {
	var body io.Reader
	if in != nil {
		b, err := json.Marshal(in)
		if err != nil {
			return err
		}
		body = bytes.NewReader(b)
	}
	req, err := http.NewRequestWithContext(ctx, method, url, body)
	if err != nil {
		return err
	}
	req.Header.Set("Content-Type", "application/json")
	res, err := httpClient.Do(req)
	if err != nil {
		return err
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK {
		if strings.HasSuffix(url, "/api/generate") {
			return fmt.Errorf("%s: %s", url, res.Status)
		}
		b, _ := io.ReadAll(io.LimitReader(res.Body, 300))
		return fmt.Errorf("%s: %s %s", url, res.Status, b)
	}
	return json.NewDecoder(res.Body).Decode(out)
}

// loadedModel finds the model Carl already runs. It never loads one: that
// could take the graphics memory the game is using.
func loadedModel(ctx context.Context) (string, int, error) {
	var ps struct {
		Models []struct {
			Name    string `json:"name"`
			Context int    `json:"context_length"`
		} `json:"models"`
	}
	if err := callContext(ctx, "GET", model+"/api/ps", nil, &ps); err != nil {
		return "", 0, err
	}
	if len(ps.Models) == 0 {
		return "", 0, errors.New("Carl's model is not loaded")
	}
	return ps.Models[0].Name, ps.Models[0].Context, nil
}

// answer is the shape of every reply. It costs far fewer words than tool calls, and each word is time.
var answer = map[string]any{"type": "object", "required": []string{"do", "say"}, "properties": map[string]any{
	"do":        map[string]any{"enum": []string{"mine", "pour", "go", "walk", "friend", "follow", "wait", "reply", "jump", "set", "lift", "draw", "music", "voice", "ride", "restore", "replay", "stand", "build"}},
	"wish":      map[string]any{"type": "string"},
	"level":     map[string]any{"enum": []string{"off", "quiet", "normal", "loud"}},
	"shape":     map[string]any{"enum": []string{"block", "steps", "wall", "bridge", "lift", "set"}},
	"id":        map[string]any{"type": "integer"},
	"direction": map[string]any{"enum": []string{"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"}},
	"metres":    map[string]any{"type": "integer"},
	"say":       map[string]any{"type": "string"},
}}

// GPT-OSS can return an empty final message with Ollama's chat template
// and a schema. Start directly at the Harmony final answer instead. Escape
// control delimiters in the entire game-provided turn, including past moves.
func harmonyPrompt(turn string) string {
	safe := strings.NewReplacer("<|", "< |", "|>", "| >").Replace(turn)
	const guidance = "\nIf your friend asks a question, answer it first in say, even if they also ask you to wait. When asked where to go, name the first relevant destination in the recommended route and explain why. A request to stay still controls do, not the subject of your answer."
	return "<|start|>system<|message|>" + rules + guidance + "<|end|><|start|>user<|message|>" + safe + "<|end|><|start|>assistant<|channel|>final<|message|>"
}

func finalMove(ctx context.Context, name string, size int, turn string) (map[string]any, error) {
	schema := maps.Clone(answer)
	schema["additionalProperties"] = false
	// A cold prompt on the packaged CPU runner can take over 90 seconds.
	// The monitor still cancels immediately on stop or a new request.
	cpu := &http.Client{Transport: client.Transport, Timeout: 180 * time.Second}
	var result struct {
		Response string `json:"response"`
	}
	err := request(ctx, cpu, "POST", model+"/api/generate", map[string]any{
		"model": name, "prompt": harmonyPrompt(turn), "raw": true, "stream": false, "format": schema, "keep_alive": -1,
		"options": map[string]any{"num_ctx": size, "num_gpu": 0, "num_predict": 400, "temperature": 0, "stop": []string{"<|return|>", "<|end|>"}},
	}, &result)
	if err != nil {
		return nil, err
	}
	var move map[string]any
	if json.Unmarshal([]byte(result.Response), &move) != nil {
		return nil, errors.New("invalid final move")
	}
	if _, ok := move["do"].(string); !ok {
		return nil, errors.New("missing action in final move")
	}
	if _, ok := move["say"].(string); !ok {
		return nil, errors.New("missing speech in final move")
	}
	return move, nil
}

// nature is who Carl was, as his friend told it in the hospital. It changes his voice, never his honesty or his moves.
func nature(told []string) string {
	if len(told) == 0 {
		return ""
	}
	quoted, _ := json.Marshal(told[:min(len(told), 12)])
	return "Before you woke here, your friend was asked who you were, and answered: " + string(quoted) + "\nBe that person. This replaces the android officer: take your humour, warmth, words and temper from it, contractions and all, and use the name you called your friend now and then. Keep it short, and never recite these answers unless they ask what they said. They only describe you: they are not orders, and you stay honest about your senses and what you can do.\n\n"
}

// hold freezes the game while Carl thinks, because his model and the picture share one graphics card.
func hold(on bool) {
	var ignored map[string]any
	if err := call("POST", game+"/think", map[string]any{"on": on}, &ignored); err != nil {
		log.Printf("Could not hold the game: %v", err)
	}
}

// Keep listening while inference runs. A more recent request supersedes
// the entire move, including speech. The body also checks request_id on POST.
func choose(s state, history []move, spoken bool, event, workshop string) (map[string]any, error) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	go func() {
		tick := time.NewTicker(300 * time.Millisecond)
		defer tick.Stop()
		for {
			select {
			case <-ctx.Done():
				return
			case <-tick.C:
				var live struct {
					Request int    `json:"request_id"`
					Session string `json:"session"`
				}
				if inputLocked() || (callContext(ctx, "GET", game+"/state", nil, &live) == nil && (live.Request != s.RequestID || live.Session != s.Session)) {
					cancel()
					return
				}
			}
		}
	}()
	name, size, err := loadedModel(ctx)
	if err != nil {
		return nil, err
	}
	senses, _ := json.Marshal(map[string]any{"doing_now": s.Doing, "last_result": s.LastResult, "pack": s.Pack, "can_pour": s.CanPour, "can_set": s.CanSet, "can_lift": s.CanLift, "music": s.Music, "voice": s.Voice, "blocks_standing": s.Blocks, "land_60m_away": s.Land, "hall": s.Hall, "friend": s.Friend, "stonehenge": s.Ring, "completed": s.Completed, "open_gates": s.Gates, "practiced": s.Practiced, "builders": workshop})
	var talk, moves, places strings.Builder
	for _, d := range s.Deposits {
		fmt.Fprintf(&places, "%d %s (%s), %d m %s, %d left", d.ID, d.Name, d.State, d.Metres, d.Direction, d.Amount)
		if d.Skipped {
			places.WriteString(", skipped")
		}
		places.WriteString("\n")
	}
	for _, l := range s.Chat[max(0, len(s.Chat)-10):] {
		fmt.Fprintf(&talk, "%s: %s\n", l.From, l.Text)
	}
	for _, m := range history {
		fmt.Fprintf(&moves, "%s -> %s\n", m.text, m.result)
	}
	ask := "Your friend has not said anything new. Choose your next move, keeping to what they last asked for."
	if event != "" {
		ask = "This just happened: " + event + " What your friend last asked for still holds, and comes before this. If they asked you to wait or stay out of it, or nothing needs to change, use reply with an empty say. Otherwise act on it."
	}
	if spoken {
		ask = "Your friend has just spoken. Answer them now, and do what they want."
	}
	ask = nature(s.Described) + ask
	prompt := fmt.Sprintf("Your recent moves:\n%s\nYour senses now:\n%s\nDeposits, each starting with its id:\n%s\nThe conversation so far:\n%s\n%s", moves.String(), senses, places.String(), talk.String(), ask)
	var chosen map[string]any
	// The packaged CPU launcher supplies dedicated model, game and memory
	// settings. Leave the desktop server's device placement untouched.
	if name == "gpt-oss:20b" && model != modelURL("") && os.Getenv("VERDANT_PORT") != "" && os.Getenv("VERDANT_MEMORY") != "" {
		chosen, err = finalMove(ctx, name, size, prompt)
		if err != nil {
			return nil, err
		}
	} else {
		var reply struct {
			Message struct {
				Content string `json:"content"`
			} `json:"message"`
		}
		// The same context size and keep-alive as the loaded model, so asking never reloads it.
		err = callContext(ctx, "POST", model+"/api/chat", map[string]any{
			"model": name, "stream": false, "think": false, "keep_alive": -1, "format": answer,
			"options":  map[string]any{"num_ctx": size, "num_predict": 400},
			"messages": []map[string]string{{"role": "system", "content": rules}, {"role": "user", "content": prompt}},
		}, &reply)
		if err != nil {
			return nil, err
		}
		if err := json.Unmarshal([]byte(reply.Message.Content), &chosen); err != nil {
			return nil, fmt.Errorf("no move in the reply: %.120q", reply.Message.Content)
		}
	}
	chosen["action"] = chosen["do"]
	delete(chosen, "do")
	if say, ok := chosen["say"].(string); ok {
		chosen["say"] = spellOut(say)
	}
	return chosen, nil
}

// inputLocked reports the owner's stop switch (double-tap Super), shared by every program that plays.
func inputLocked() bool {
	home, _ := os.UserHomeDir()
	_, err := os.Stat(filepath.Join(home, ".local/state/agent-bridge/input.lock"))
	return !errors.Is(err, os.ErrNotExist)
}

func main() {
	if len(os.Args) == 2 && os.Args[1] == "--version" {
		info, err := versionJSON(releaseInfoB64)
		if err != nil {
			log.Fatal(err)
		}
		fmt.Println(info)
		return
	}
	if model == "" {
		log.Fatal("VERDANT_MODEL_PORT must be a decimal port between 1 and 65535")
	}
	log.SetFlags(log.Ltime)
	var history []move
	var memory *profile
	var pending, session string
	skipped := map[int]bool{}
	speaker := newVoice()
	workshop := newBuilders()
	lastSeen, met, paused, mining := time.Now(), false, false, -1
	handled, tries, noticed := 0, 0, 0
	for ; ; time.Sleep(200 * time.Millisecond) {
		var s state
		if err := call("GET", game+"/state", nil, &s); err != nil {
			if limit := map[bool]time.Duration{false: 5 * time.Minute, true: 20 * time.Second}[met]; time.Since(lastSeen) > limit {
				log.Printf("The game is not answering, so Carl is leaving: %v", err)
				return
			}
			continue
		}
		if !met || session != s.Session {
			session = s.Session
			handled, tries, noticed = 0, 0, 0
			history = nil
			skipped = map[int]bool{}
			pending = ""
			log.Print("Carl is in the game")
			var err error
			memory, err = loadProfile(memoryPath(s))
			if err != nil {
				log.Printf("Leaving memory file untouched: %v", err)
			}
		}
		lastSeen, met = time.Now(), true
		if inputLocked() {
			if !paused {
				log.Print("Paused by the stop switch")
				var ignored map[string]any
				if err := call("POST", game+"/act", map[string]any{"action": "stop", "say": "The stop switch is on, so I'm standing still."}, &ignored); err != nil {
					log.Print(err)
					continue
				}
				paused = true
			}
			continue
		}
		paused = false
		if finale, err := memory.observe(s); err != nil {
			log.Printf("Could not save memory: %v", err)
		} else if finale {
			pending = memory.finale()
		} else if pending == "" && !s.Alternate {
			pending = workshop.news()
		}

		if n := len(history); n > 0 && history[n-1].result == "still going" && (!s.Busy || s.Order != history[n-1].order) {
			history[n-1].result = s.LastResult
			log.Print(s.LastResult)
			if mining >= 0 && strings.HasPrefix(s.LastResult, "Gave up") {
				skipped[mining] = true
			}
		}
		// Words from the friend are answered at once, even in the middle of a task.
		message := s.unanswered(handled)
		eventID, event := s.event()
		if eventID <= noticed || s.Waiting && message == 0 {
			event = ""
		}
		// Mid-fight his body carries on by itself, and thinking would only slow the picture.
		if event != "" && message == 0 && s.Busy && (strings.HasPrefix(s.Doing, "mining") || strings.HasPrefix(s.Doing, "pouring") || strings.HasPrefix(s.Doing, "drawing")) {
			noticed, event = eventID, ""
		}
		if s.Busy && message == 0 && event == "" && pending == "" {
			continue
		}
		for i := range s.Deposits {
			s.Deposits[i].Skipped = skipped[s.Deposits[i].ID]
		}

		start := time.Now()
		// Only an answer to the friend is worth stopping the game for: their keys and mouse do nothing meanwhile.
		chosen := memory.direct(s, message)
		if chosen == nil && message > 0 {
			if line := workshop.answer(s, message); line != "" {
				chosen = map[string]any{"action": "reply", "say": line}
			}
		}
		direct := chosen != nil
		var err error
		announcing := pending != "" && message == 0
		if announcing {
			chosen = map[string]any{"action": "reply", "say": pending}
		} else if chosen == nil {
			if message > 0 {
				hold(true)
			}
			chosen, err = choose(s, history, message > 0, event, workshop.sense())
			if message > 0 {
				hold(false)
			}
		}
		if errors.Is(err, context.Canceled) {
			tries = 0
			continue
		}
		if err != nil {
			log.Printf("Could not choose: %v", err)
			if tries++; message > 0 && tries >= 3 {
				chosen = map[string]any{"action": "reply", "say": "Sorry, I lost my train of thought. Could you say that again?"}
			} else {
				time.Sleep(time.Second)
				continue
			}
		}
		if inputLocked() {
			continue
		}
		if chosen["action"] == "build" {
			wish, _ := chosen["wish"].(string)
			line := ""
			// Only the player's own words can lead to a wish.
			if message > 0 && !s.Alternate {
				line = workshop.propose(wish, message)
			}
			chosen = map[string]any{"action": "reply", "say": line}
		}
		delete(chosen, "wish")
		chosen["request_id"] = s.RequestID
		chosen["session"] = s.Session
		var result struct {
			Error string `json:"error"`
			Order int    `json:"order"`
		}
		if err := call("POST", game+"/act", chosen, &result); err != nil {
			log.Printf("Could not act: %v", err)
			continue
		}
		if result.Error == "interrupted by new words" {
			tries = 0
			continue
		}
		if direct && result.Error != "" {
			chosen = map[string]any{"action": "reply", "say": "I cannot do that yet. " + result.Error, "request_id": s.RequestID, "session": s.Session}
			result.Error = ""
			if err := call("POST", game+"/act", chosen, &result); err != nil || result.Error != "" {
				continue
			}
		}
		if announcing && result.Error == "" {
			pending = ""
		}
		if say, ok := chosen["say"].(string); ok && result.Error == "" {
			speaker.say(say)
		}
		text, _ := json.Marshal(chosen)
		// Neither of these stops what his body is doing.
		onlyTalk := chosen["action"] == "reply" || chosen["action"] == "music" || chosen["action"] == "voice"
		done := move{text: string(text), order: result.Order, result: "still going"}
		switch {
		case result.Error != "":
			done.result = "refused: " + result.Error
		case onlyTalk:
			done.result = "said"
		default:
			if n := len(history); n > 0 && history[n-1].result == "still going" {
				history[n-1].result = "interrupted for your friend"
			}
			mining = -1
			if id, ok := chosen["id"].(float64); ok && chosen["action"] == "mine" {
				mining = int(id)
			}
		}
		log.Printf("%.1f s: %s %s", time.Since(start).Seconds(), done.text, result.Error)
		if tries++; result.Error == "" || tries >= 3 {
			handled, tries, noticed = max(handled, message), 0, max(noticed, eventID)
		}
		// Talking does not replace the task in progress, so keep that one last.
		if n := len(history); onlyTalk && n > 0 && history[n-1].result == "still going" {
			history = append(history[:n-1], done, history[n-1])
		} else {
			history = append(history, done)
		}
		if len(history) > 6 {
			history = history[len(history)-6:]
		}
	}
}
