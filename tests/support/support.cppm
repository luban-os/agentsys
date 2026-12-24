// luban.agentsys.test: a system for the tests. It starts nothing and judges nothing by itself: what it answers is what a
// case sets (or overrides), and what it was asked is kept, in order.
export module luban.agentsys.test;

import std;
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
    std::vector<Ran>           ran;
    std::vector<Tried>         tried;
    std::vector<Event>         told;         // by `happened`
    std::vector<std::uint64_t> told_up;
    std::vector<Json>          noted;

    Result<void> judge(const Asker& who, const Would& would) override { return judging(who, would); }
    bool         sees(const Asker& who, std::string_view place) override { return seeing(who, place); }
    Result<std::vector<Run>> runs(bool ended, As as) override { return listing(ended, as); }
    Result<RunId>    start(const Start& start) override {
        keep(started, start);
        return starting(start);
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
    State    state() override { return current; }
    Happened events(std::uint64_t, As) override { return news; }
    void     told_up_to(std::uint64_t id) override { keep(told_up, id); }
    void     happened(Weight weight, std::string_view kind, std::string place, std::string what) override {
        keep(told, {.weight = weight, .kind = std::string{kind}, .place = std::move(place), .what = std::move(what)});
    }
    void        note(Json what) override { keep(noted, std::move(what)); }
    std::optional<Tail> end_of(const std::filesystem::path& directory, std::string_view beneath, std::size_t most) override { return end_of_one(directory, beneath, most); }
    std::string without_secrets(std::string_view text) override { return hiding(text); }

private:
    template <class T>
    void keep(std::vector<T>& list, std::type_identity_t<T> one) {
        const std::scoped_lock held{lock_};
        list.push_back(std::move(one));
    }

    std::mutex lock_;    // of the lists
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
