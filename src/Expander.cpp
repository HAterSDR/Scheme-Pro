#include "Expander.h"
#include "Exception.h"

namespace Expander {
    using Datum = Datum_Utility::Datum;
    using PairDatum = Datum_Utility::PairDatum;
    using DatumType = Datum_Utility::Datum_Type;

    Datum symbol(const std::string& name) {
        return Datum(new Datum_Utility::SymbolDatum(name));
    }

    Datum nil() {
        return Datum_Utility::NilAccessor::nil_datum();
    }

    Datum make_list(std::vector<Datum> items, Datum tail) {
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            tail = Datum(new PairDatum(std::make_pair(*it, tail)));
        return tail;
    }

    Datum make_list(std::vector<Datum> items) {
        return make_list(std::move(items), nil());
    }

    std::optional<std::vector<Datum>> as_proper_list(Datum value) {
        std::vector<Datum> items;
        while (value.getType() == DatumType::D_Pair) {
            auto pair = std::static_pointer_cast<PairDatum>(value.base);
            items.push_back(pair->value.first);
            value = pair->value.second;
        }
        if (value.getType() != DatumType::D_NIL)
            return std::nullopt;
        return items;
    }

    bool is_symbol(const Datum& value, const std::string& name) {
        if (value.getType() != DatumType::D_Symbol)
            return false;
        return std::static_pointer_cast<Datum_Utility::SymbolDatum>(
            value.base)->value == name;
    }
    //以上是辅助函数
    struct Expander::Impl {
        // TODO Expander: design persistent macro, definition-section and hygiene state.

    };

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    Expander::~Expander() = default;
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& data)
    {
        // TODO Expander: use impl_ to expand one datum or record a macro definition.
        return data;
    }

    void Expander::register_aliases(Frame::CompileEnv&) const
    {
        // TODO Expander: register definition-site aliases from impl_ in the compile environment.
        return;
    }
}
