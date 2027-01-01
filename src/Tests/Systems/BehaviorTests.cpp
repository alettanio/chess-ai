// Behavior trees with a host that only writes down what it is asked to do.
#include "Check.hpp"
#include "AI/BehaviorTree.hpp"
#include "Core/Types.hpp"
#include <random>
namespace {
using R = EBehaviorResult;
struct FHost : IBehaviorHost {
    std::string log;
    std::map<std::string, float> lasts;             ///< Seconds that "Say" tasks with this text take.
    std::map<std::string, bool> answers;
    std::map<std::string, std::shared_ptr<const FBehaviorTree>> trees;
    float chance = .5f;
    R StartTask(FBehaviorContext& c) override { const auto text = c.Text("Text"); log += "+" + text + " "; if (text == "bad") return R::Failed; return lasts[text] > 0 ? R::Running : R::Succeeded; }
    R TickTask(FBehaviorContext& c) override { return c.time >= lasts[c.Text("Text")] - .001f ? R::Succeeded : R::Running; }
    void StopTask(FBehaviorContext& c) override { log += "-" + c.Text("Text") + " "; }
    void RunService(FBehaviorContext& c) override { log += "s" + c.Text("Function") + " "; }
    bool Check(FBehaviorContext& c) override { return answers[c.Text("Function")]; }
    std::shared_ptr<const FBehaviorTree> LoadTree(const std::string& name) override { return trees[name]; }
    float Random() override { return chance; }
    std::string Take() { return std::exchange(log, {}); }
};
struct FBuild {
    FBehaviorTree tree;
    uint32_t Add(const char* type, uint32_t parent = 0, const char* text = nullptr) { const auto id = tree.Add(type); if (text) tree.Find(id)->values.Set("Text", text); if (parent) CHECK(tree.Connect(parent, id).empty()); return id; }
    uint32_t Say(uint32_t parent, const char* text) { return Add("Say", parent, text); }
    FBehaviorPart& Rule(uint32_t node, const char* type, std::initializer_list<std::pair<const char*, FJson>> values = {}) { auto& rules = tree.Find(node)->rules; rules.push_back({type, FJson::Object()}); for (const auto& [name, value] : values) rules.back().values.Set(name, value); return rules.back(); }
    void Key(const char* name, FBoardValue usual = {}) { tree.keys.push_back({name, usual.kind == EBoardKind::Nothing ? EBoardKind::Number : usual.kind, usual}); }
    std::shared_ptr<const FBehaviorTree> Done() { return std::make_shared<FBehaviorTree>(tree); }
};
std::string Play(const std::shared_ptr<const FBehaviorTree>& tree, FHost& host, FBlackboard& board, int steps, float seconds = .1f) { FBehaviorRunner runner(tree); for (int i = 0; i < steps; ++i) runner.Tick(seconds, board, host); return host.Take(); }

void Basics() {
    FHost host;
    FBlackboard board;
    { FBuild b; const auto s = b.Add("Sequence"); b.Say(s, "a"); b.Say(s, "b"); b.Say(s, "bad"); b.Say(s, "c"); FBehaviorRunner r(b.Done()); CHECK(r.Tick(.1f, board, host) == R::Failed && host.Take() == "+a +b +bad "); }
    { FBuild b; const auto s = b.Add("Selector"); b.Say(s, "bad"); b.Say(s, "b"); b.Say(s, "c"); FBehaviorRunner r(b.Done()); CHECK(r.Tick(.1f, board, host) == R::Succeeded && host.Take() == "+bad +b "); }
    // A running child is continued and not begun again.
    host.lasts["long"] = .3f;
    { FBuild b; const auto s = b.Add("Sequence"); b.Say(s, "long"); b.Say(s, "b"); FBehaviorRunner r(b.Done()); CHECK(r.Tick(.1f, board, host) == R::Running && r.Tick(.1f, board, host) == R::Running && r.ActivePath() == std::vector<std::string>({"Sequence", "Say"})); r.Tick(.1f, board, host); CHECK(r.Tick(.1f, board, host) == R::Succeeded && host.Take() == "+long +b "); r.Tick(.1f, board, host); r.Stop(board, host); CHECK(host.Take() == "+long -long "); }
    { FBuild b; const auto p = b.Add("Parallel"); b.Say(p, "long"); b.Say(p, "b"); b.tree.Find(p)->values.Set("Ends", "when one is done"); CHECK(Play(b.Done(), host, board, 1) == "+long +b -long "); }
    { FBuild b; const auto s = b.Add("Sequence"); const auto w = b.Add("Wait", s); b.tree.Find(w)->values.Set("Seconds", "$Pause"); b.Say(s, "b"); b.Key("Pause", .25f); CHECK(Play(b.Done(), host, board, 3).empty() && Play(b.Done(), host, board, 5) == "+b "); }
    { FBuild b; const auto r = b.Add("Random"); b.Say(r, "a"); b.Say(r, "b"); b.Say(r, "c"); std::mt19937 random(1); std::map<std::string, int> counts; for (int i = 0; i < 300; ++i) { struct FDice : FHost { std::mt19937* m; float Random() override { return std::uniform_real_distribution<float>(0, 1)(*m); } } dice; dice.m = &random; ++counts[Play(b.Done(), dice, board, 1)]; } CHECK(counts.size() == 3 && counts["+a "] > 70 && counts["+b "] > 70); }
    {
        FBuild inner; const auto s = inner.Add("Sequence"); inner.Say(s, "x"); inner.Say(s, "long"); host.trees["Other"] = inner.Done();
        FBuild b; const auto o = b.Add("Sequence"); const auto t = b.Add("Run Tree", o); b.tree.Find(t)->values.Set("Tree", "Other"); b.Say(o, "after");
        FBehaviorRunner r(b.Done());
        r.Tick(.1f, board, host);
        CHECK(host.Take() == "+x +long " && r.ActivePath().size() == 4 && r.Inner(t));
        r.Stop(board, host);
        CHECK(host.Take() == "-long " && !r.Inner(t));
    }
    { FBuild b; const auto s = b.Add("Sequence"); auto set = [&](const char* how, const char* value) { const auto n = b.Add("Set Value", s); b.tree.Find(n)->values.Set("Key", "Count"); b.tree.Find(n)->values.Set("How", how); b.tree.Find(n)->values.Set("Value", value); }; b.Key("Count", 5); set("add", "3"); set("add", "$Count"); Play(b.Done(), host, board, 1); CHECK(board.Get("Count").number == 16); }
}
void Rules() {
    FHost host;
    FBlackboard board;
    host.lasts["long"] = 10;
    {
        // The more important child interrupts the other one as soon as its condition fits, and is interrupted when it no longer does.
        FBuild b; const auto s = b.Add("Selector"); const auto attack = b.Say(s, "long"), walk = b.Say(s, "walk"); b.tree.Find(attack)->values.Set("Text", "attack"); host.lasts["attack"] = host.lasts["walk"] = 10;
        b.Rule(attack, "Check", {{"Key", "Target"}, {"Test", "is set"}, {"Interrupt", "both"}}); b.Key("Target"); (void)walk;
        FBehaviorRunner r(b.Done());
        r.Tick(.1f, board, host); r.Tick(.1f, board, host);
        CHECK(host.Take() == "+walk ");
        board.Set("Target", FBoardValue::Object(4)); r.Tick(.1f, board, host);
        CHECK(host.Take() == "-walk +attack ");
        board.Clear("Target"); r.Tick(.1f, board, host);
        CHECK(host.Take() == "-attack +walk ");
    }
    {
        FBuild b; const auto s = b.Add("Selector"); const auto a = b.Say(s, "a"); b.Say(s, "b"); b.Rule(a, "Cooldown", {{"Seconds", .35}});
        CHECK(Play(b.Done(), host, board, 5) == "+a +b +b +b +a ");
    }
    { FBuild b; const auto s = b.Add("Selector"); const auto a = b.Say(s, "long"); b.Say(s, "b"); b.Rule(a, "Time Limit", {{"Seconds", .2}}); CHECK(Play(b.Done(), host, board, 3) == "+long -long +b "); }
    { FBuild b; const auto s = b.Add("Sequence"); const auto a = b.Say(s, "a"); b.Say(s, "b"); b.Rule(a, "Repeat", {{"Times", 3}}); CHECK(Play(b.Done(), host, board, 3) == "+a +a +a +b "); }
    { FBuild b; const auto s = b.Add("Sequence"); const auto a = b.Say(s, "bad"); b.Say(s, "b"); b.Rule(a, "Always Works"); const auto c = b.Say(s, "c"); b.Rule(c, "Invert"); b.Say(s, "d"); CHECK(Play(b.Done(), host, board, 1) == "+bad +b +c "); }
    { FBuild b; const auto a = b.Say(0, "a"); b.Rule(a, "Chance", {{"Percent", 40}}); CHECK(Play(b.Done(), host, board, 1).empty()); host.chance = .3f; CHECK(Play(b.Done(), host, board, 1) == "+a "); host.chance = .5f; }
    { FBuild b; const auto a = b.Say(0, "long"); b.Rule(a, "Ask Function", {{"Function", "Ready"}}); b.tree.Find(a)->services.push_back({"Update Function", FJson::Object()}); b.tree.Find(a)->services[0].values.Set("Function", "Look"); b.tree.Find(a)->services[0].values.Set("Interval", .25); CHECK(Play(b.Done(), host, board, 2).empty()); host.answers["Ready"] = true; CHECK(Play(b.Done(), host, board, 7) == "sLook +long sLook sLook "); }
}
void Choices() {
    FHost host;
    FBlackboard board;
    host.lasts["eat"] = host.lasts["sleep"] = 100;
    {
        FBuild b; const auto u = b.Add("Utility"); b.tree.Find(u)->values.Set("Interval", .2); b.tree.Find(u)->values.Set("Loyalty", .25);
        const auto eat = b.Say(u, "eat"), sleep = b.Say(u, "sleep");
        b.Rule(eat, "Score", {{"Key", "Hunger"}, {"To", 10}}); b.Rule(sleep, "Score", {{"Key", "Tired"}, {"To", 10}}); b.Key("Hunger", 6); b.Key("Tired", 5);
        FBehaviorRunner r(b.Done());
        r.Tick(.1f, board, host);
        CHECK(host.Take() == "+eat " && std::abs(r.StateOf(eat)->score - .6f) < .001f);
        board.Set("Tired", 7); for (int i = 0; i < 4; ++i) r.Tick(.1f, board, host);
        CHECK(host.Take().empty());                     // not enough better
        board.Set("Tired", 9); for (int i = 0; i < 4; ++i) r.Tick(.1f, board, host);
        CHECK(host.Take() == "-eat +sleep ");
    }
    {
        FBuild b; const auto m = b.Add("State Machine");
        host.lasts["guard"] = 100; host.lasts["hunt"] = 100; host.lasts["search"] = .3f;
        const auto guard = b.Say(m, "guard"), hunt = b.Say(m, "hunt"), search = b.Say(m, "search");
        b.tree.Find(guard)->name = "Guard"; b.tree.Find(hunt)->name = "Hunt"; b.tree.Find(search)->name = "Search"; b.Key("Enemy");
        b.Rule(guard, "Go To", {{"State", "Hunt"}, {"When", "the check fits"}, {"Key", "Enemy"}, {"Test", "is set"}});
        b.Rule(hunt, "Go To", {{"State", "Search"}, {"When", "the check fits"}, {"Key", "Enemy"}, {"Test", "is not set"}, {"After", .2}});
        b.Rule(search, "Go To", {{"State", "Guard"}, {"When", "it has ended"}});
        CHECK(b.tree.Check().empty());
        FBehaviorRunner r(b.Done());
        r.Tick(.1f, board, host);
        board.Set("Enemy", true); r.Tick(.1f, board, host); r.Tick(.1f, board, host);
        board.Clear("Enemy"); for (int i = 0; i < 8; ++i) r.Tick(.1f, board, host);
        const auto log = host.Take();
        std::cout << "  states: " << log << "\n";
        CHECK(log == "+guard -guard +hunt -hunt +search +guard ");
    }
}
void Data() {
    FBuild b;
    const auto s = b.Add("Selector"), a = b.Add("Sequence", s), c = b.Say(a, "x");
    CHECK(!b.tree.Connect(c, s).empty() && !b.tree.Connect(a, s).empty() && !b.tree.Connect(a, a).empty());
    b.Rule(a, "Check", {{"Key", "Nobody"}});
    b.tree.Find(c)->place = {12, -3.5f};
    b.Key("Home", glm::vec3(1, 2, 3));
    const auto lonely = b.Add("Wait");
    auto problems = b.tree.Check();
    CHECK(problems.size() == 2 && std::any_of(problems.begin(), problems.end(), [&](const auto& p) { return p.node == lonely; }));
    const auto json = b.tree.ToJson();
    const auto read = FBehaviorTree::FromJson(json);
    CHECK(EqualJson(read.ToJson(), json) && read.keys[0].usual.place.y == 2 && read.Find(c)->place.y == -3.5f && read.ParentOf(c) == a);
    b.tree.Remove(a);
    CHECK(!b.tree.ParentOf(c) && b.tree.Find(s)->children.empty());
    FBlackboard group, own;
    own.parent = std::shared_ptr<FBlackboard>(&group, [](FBlackboard*) {});
    int changes = 0;
    own.onChanged = [&](const std::string&, const FBoardValue&) { ++changes; };
    group.Set("Alarm", true); own.Set("A", 1); own.Set("A", 1); own.Set("A", 2);
    CHECK(own.Has("Alarm") && !group.Has("A") && changes == 2);
    // Any damage gives a tree that can run.
    const auto text = json.ToString(0);
    std::mt19937 random(3);
    int parsed = 0;
    FHost host;
    for (int i = 0; i < 3000; ++i) {
        auto broken = text;
        for (int k = 0; k < 3; ++k) broken[random() % broken.size()] = text[random() % text.size()];
        FJson bad;
        if (!FJson::Parse(broken, bad)) continue;
        ++parsed;
        FBlackboard board;
        Play(std::make_shared<FBehaviorTree>(FBehaviorTree::FromJson(bad)), host, board, 3);
    }
    std::cout << "  " << parsed << " damaged trees ran\n";
    CHECK(parsed > 50);
    // A tree of a thousand characters.
    FBuild big; const auto root = big.Add("Selector");
    for (int i = 0; i < 10; ++i) { const auto q = big.Add("Sequence", root); big.Rule(q, "Check", {{"Key", "K" + std::to_string(i)}, {"Interrupt", "both"}}); big.Say(q, "a"); big.Key(("K" + std::to_string(i)).c_str(), i == 9 ? 1 : 0); }
    host.lasts["a"] = 1e9f;
    std::vector<FBehaviorRunner> runners(1000, FBehaviorRunner(big.Done()));
    std::vector<FBlackboard> boards(1000);
    for (size_t i = 0; i < runners.size(); ++i) runners[i].Tick(.1f, boards[i], host);
    const double time = Milliseconds([&] { for (int k = 0; k < 10; ++k) for (size_t i = 0; i < runners.size(); ++i) runners[i].Tick(.1f, boards[i], host); }) / 10;
    std::cout << "  1000 characters with trees of 21 nodes: " << time << " ms per step\n";
    CHECK(time < 12);
}
}
int main() { Basics(); Rules(); Choices(); Data(); return Finish("Behavior trees"); }
