// Coherent retail run identity, from the r97 join runtime.
struct LiveRun {
    bool live{},ended{};
    world_import::Settings settings{};
    std::uint64_t structure{};
    BoardKey key{};
};
LiveRun ReadRun() {
    auto read=[](std::uint64_t at,auto& value){return Read(static_cast<std::uintptr_t>(at),value);};
    const auto c=world_runtime::CaptureContext(read,gameBase);
    LiveRun out;
    out.ended=c.readable&&(!c.noReturn||!c.active);
    if(!c.readable || c.noReturn!=1 || c.active!=1 || c.difficultyOverride || !c.installedStructure || c.preset<0 || c.preset>6)return out;
    std::array<std::uint32_t,5> axes{};
    for(std::size_t i=0;i<axes.size();++i) {
        if(c.preset==6 && (c.axes[i]<0 || c.axes[i]>5))return out;
        axes[i]=static_cast<std::uint32_t>(c.axes[i]);
    }
    out.live=true;
    out.settings=world_import::Effective(c.mode,c.seed,c.installedTemplate,static_cast<std::uint32_t>(c.preset),axes);
    out.structure=c.installedStructure;
    out.key={c.installedStructure,c.installedTemplate,c.seed,c.mode,static_cast<std::uint64_t>(c.preset),
        (static_cast<std::uint64_t>(axes[0])<<32)|axes[1],(static_cast<std::uint64_t>(axes[2])<<32)|axes[3],axes[4]};
    return out;
}
