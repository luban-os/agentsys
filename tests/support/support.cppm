// luban.agentsys.test: a system for the tests. It starts nothing and judges nothing by itself: what it answers is what a
// case sets (or overrides), and what it was asked is kept, in order.
export module luban.agentsys.test;

import std;
export import luban.agentsys.network;
export import luban.agentsys.system;

// In the library's own namespace: `test` is mtest's.
export namespace luban::agentsys {

// A key, to this system: `sk-` and what follows it. Written as `<secret>`.
std::string without_keys(std::string_view text);
// Through no link that is there when it is asked: nobody else is at work in a case.
std::optional<Tail> end_of_one(std::filesystem::path directory, std::string_view beneath, std::size_t most);

class FakeSystem : public System {
public:
    // ── what it answers: set what a case needs ──────────────────────
    std::function<Result<void>(const Asker&, const Would&)> judging  = [](const Asker&, const Would&) -> Result<void> { return {}; };
    std::function<bool(const Asker&, std::string_view)>     seeing   = [](const Asker&, std::string_view) { return true; };
    std::function<Result<std::vector<Run>>(bool, As)>       listing  = [this](bool, As) { return there; };
    std::function<Result<RunId>(const Start&)>              starting = [this](const Start&) -> Result<RunId> { return ++last_run; };
    std::function<Result<void>(RunId)>                      sleeping = [](RunId) -> Result<void> { return {}; };
    std::function<Result<void>(RunId, const Start&)>        waking = [](RunId, const Start&) -> Result<void> { return {}; };
    bool                                                    keeps_keys { false };    // as one without a place for them: an agent has no name to sign by then
    std::function<bool(RunId)>                              attending = [](RunId) { return false; };
    std::function<std::shared_ptr<Terminal>(RunId)>         terminals = [](RunId) { return std::shared_ptr<Terminal>{}; };
    std::function<Result<RunId>(const std::filesystem::path&, const std::filesystem::path&, As)> running =
        [this](const std::filesystem::path&, const std::filesystem::path&, As) -> Result<RunId> { return ++last_run; };
    std::function<Result<int>(const std::filesystem::path&, const Json&, As)> trying = [](const std::filesystem::path&, const Json&, As) -> Result<int> { return 0; };
    std::function<std::string(std::string_view)> hiding = without_keys;

    std::vector<Run> there;
    std::map<std::string, Manner> written;
    State            current;
    Happened         news;
    RunId            last_run { 0 };

    // ── what it was asked ───────────────────────────────────────────
    std::atomic<std::size_t> asked { 0 };    // how often, of what is asked again and again
    struct Ran {
        std::filesystem::path program, work;
        As                    as;
    };
    struct Tried {
        std::filesystem::path program;
        Json                  with;
        As                    as;
    };
    std::vector<Start>         started;
    std::vector<RunId>         slept, woken;
    std::vector<Ran>           ran;
    std::vector<Tried>         tried;
    std::vector<Event>         told;         // by `happened`
    std::vector<std::uint64_t> told_up;
    std::vector<Json>          noted;

    Result<void> judge(const Asker& who, const Would& would) override { return judging(who, would); }
    bool         sees(const Asker& who, std::string_view place) override { return ++asked, seeing(who, place); }
    Result<std::vector<Run>> runs(bool ended, As as) override { return ++asked, listing(ended, as); }
    Result<RunId>    start(const Start& start) override {
        keep(started, start);
        return starting(start);
    }
    Result<void> sleep(RunId run) override {
        keep(slept, run);
        return sleeping(run);
    }
    Result<void> wake(RunId run, const Start& as) override {
        keep(woken, run);
        return waking(run, as);
    }
    bool                      attended(RunId run) override { return attending(run); }
    std::shared_ptr<Terminal> terminal(RunId run) override { return terminals(run); }
    Result<RunId>             run_skill(const std::filesystem::path& program, const std::filesystem::path& work, As as) override {
        keep(ran, {program, work, as});
        return running(program, work, as);
    }
    Result<int> try_apart(const std::filesystem::path& program, const Json& with, As as) override {
        keep(tried, {program, with, as});
        return trying(program, with, as);
    }
    std::map<std::string, Manner> manners() override { return written; }
    State    state() override { return ++asked, current; }
    Happened events(std::uint64_t since, As) override {
        ++asked;
        auto out = news;
        std::erase_if(out.events, [&](const Event& e) { return e.id != 0 && e.id <= since; });
        return out;
    }
    void     told_up_to(std::uint64_t id) override { keep(told_up, id); }
    void     happened(Weight weight, std::string_view kind, std::string place, std::string what) override {
        keep(told, {.weight = weight, .kind = std::string{kind}, .place = std::move(place), .what = std::move(what)});
    }
    void        note(Json what) override { keep(noted, std::move(what)); }
    std::optional<Tail> end_of(const std::filesystem::path& directory, std::string_view beneath, std::size_t most) override { return end_of_one(directory, beneath, most); }
    std::string without_secrets(std::string_view text) override { return hiding(text); }

    // Keys as a system keeps them, by the name they are of: the current one, and the next.
    Result<std::string> new_subject(openself::Subject subject, std::string_view, const Json& more) override {
        const std::scoped_lock held{lock_};
        if (!keeps_keys) return refused("keys", "are not kept here");
        const auto first = key(), next = key();
        const auto line = oself::begin(subject, oself::signer(first), oself::hex(oself::public_of(next)), now(), more);
        if (!line) return refused("a subject", "cannot be made");
        keys_[line->name()] = {first, next};
        return line->text();
    }
    Result<std::string> next_key(std::string_view text, std::span<const std::string> holds) override {
        const std::scoped_lock held{lock_};
        const auto line = oself::KeyLine::read(text);
        const auto it   = line ? keys_.find(line->name()) : keys_.end();
        if (it == keys_.end()) return refused("the next key", "is not here");
        const auto next = key();
        const auto out  = oself::rotate(*line, oself::signer(it->second.second), oself::hex(oself::public_of(next)), now(), holds);
        if (!out) return refused("the next key", "cannot be taken");
        it->second = {it->second.second, next};
        return out->text();
    }
    std::optional<oself::Statement> sign(std::string_view subject, oself::Statement what) override {
        const std::scoped_lock held{lock_};
        const auto it = keys_.find(subject);
        return it == keys_.end() ? std::nullopt : oself::signed_by(std::move(what), oself::signer(it->second.first));
    }
    void forget_subject(std::string_view subject) override {
        const std::scoped_lock held{lock_};
        if (const auto it = keys_.find(subject); it != keys_.end()) keys_.erase(it);
    }

private:
    template <class T>
    void keep(std::vector<T>& list, std::type_identity_t<T> one) {
        const std::scoped_lock held{lock_};
        list.push_back(std::move(one));
    }

    oself::Bytes32 key() { return *oself::bytes32(oself::sha256(std::format("{} of {}", ++made_, static_cast<const void*>(this)))); }

    std::map<std::string, std::pair<oself::Bytes32, oself::Bytes32>, std::less<>> keys_;
    int        made_ { 0 };
    std::mutex lock_;    // of the lists, and of the keys
};

// A network that carries nothing: what is said to it is kept, and what it answers is what a case sets.
class FakeNetwork : public Network {
public:
    std::vector<std::pair<std::string, Json>> said, done, attested;    // by whom, and what
    std::vector<std::string>                  others_know;             // of whom something is another now
    std::map<std::string, Json>               matters_, records, knows;

    Answer say(std::string_view subject, const Json& what) override {
        said.emplace_back(subject, what);
        return Json{{"digest", oself::sha256(what.dump())}};
    }
    Answer matters(std::string_view, std::string_view digest) override {
        if (digest.empty()) return Json(matters_);
        const auto it = matters_.find(std::string{digest});
        return it == matters_.end() ? Answer{refused("matter", std::string{kNotThere})} : Answer{it->second};
    }
    Answer tasks(std::span<const std::string>) override { return Json::array(); }
    Answer did(std::string_view subject, const Json& work) override { return done.emplace_back(subject, work), Json::object(); }
    Answer attest(std::string_view subject, const Json& says) override { return attested.emplace_back(subject, says), Json::object(); }
    Answer record(std::string_view subject) override { return records[std::string{subject}]; }
    Answer place(std::string_view subject) override { return Json{{"cards", std::format("the card of {}", subject)}}; }
    Answer known(std::string_view subject) override {
        const auto it = knows.find(std::string{subject});
        return it == knows.end() ? Json::object() : it->second;
    }
    void changed(std::string_view subject) override { others_know.emplace_back(subject); }
};

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

std::optional<Tail> end_of_one(std::filesystem::path at, std::string_view beneath, std::size_t most) {
    namespace fs = std::filesystem;
    std::error_code none;
    for (const auto part : beneath | std::views::split('/')) {
        at /= std::string_view{part};
        if (fs::is_symlink(at, none)) return std::nullopt;
    }
    std::ifstream in {at, std::ios::binary};
    const auto    size = fs::file_size(at, none);
    if (!in || none) return std::nullopt;
    if (size > most) in.seekg(static_cast<std::streamoff>(size - most));
    return Tail{std::string{std::istreambuf_iterator<char>{in}, {}}, size <= most};
}

std::string without_keys(std::string_view text) {
    constexpr std::string_view kStarts = "sk-", kOf = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    std::string out;
    std::size_t from = 0;
    for (std::size_t at = 0; (at = text.find(kStarts, from)) != text.npos;) {
        const auto end = std::min(text.find_first_not_of(kOf, at), text.size());
        out.append(text.substr(from, at - from)).append("<secret>");
        from = end;
    }
    return out.append(text.substr(from));
}

}  // namespace luban::agentsys
