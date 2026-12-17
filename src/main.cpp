#include "core/Runtime.hpp"

#include <pl/Mod.hpp>

class BetterF3Mod {
public:
    static BetterF3Mod& instance() {
        static BetterF3Mod mod;
        return mod;
    }

    bool load(pl::mod::ModContext& context) {
        return betterf3::core::Runtime::get().load(context);
    }

    bool enable(pl::mod::ModContext& context) {
        return betterf3::core::Runtime::get().enable(context);
    }

    bool disable(pl::mod::ModContext& context) {
        return betterf3::core::Runtime::get().disable(context);
    }

    bool unload(pl::mod::ModContext& context) {
        return betterf3::core::Runtime::get().unload(context);
    }
};

PL_REGISTER_MOD(BetterF3Mod, BetterF3Mod::instance())
