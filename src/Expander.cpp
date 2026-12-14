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
        //生成一个末尾是tail的pair
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            tail = Datum(new PairDatum(std::make_pair(*it, tail)));
        return tail;
    }

    Datum make_list(std::vector<Datum> items) {
        //生成一个末尾是nil的pair
        return make_list(std::move(items), nil());
    }

    std::optional<std::vector<Datum>> proper_list(Datum value) {
        //判断value是不是一个以nil结尾的list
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
        //判断value对应的名字是不是name
        if (value.getType() != DatumType::D_Symbol)
            return false;
        return std::static_pointer_cast<Datum_Utility::SymbolDatum>(
            value.base)->value == name;
    }
    /*Datum expand_let(const std::vector<Datum>& form, std::size_t depth) {
        if (form.size() < 3)
            throw SchemeException::Expander_Error("let 缺少绑定或过程体");

        auto bindings = proper_list(form[1]);
        if (!bindings)
            throw SchemeException::Expander_Error("let 绑定列表格式错误");

        std::vector<Datum> names;
        std::vector<Datum> initializers;

        for (const Datum& binding : *bindings) {
            auto pair = proper_list(binding);
            if (!pair || pair->size() != 2 ||
                (*pair)[0].getType() != DatumType::D_Symbol) {
                throw SchemeException::Expander_Error("let 绑定格式错误");
            }
            names.push_back((*pair)[0]);
            initializers.push_back((*pair)[1]);
        }

        std::vector<Datum> lambda_form{
            symbol("lambda"),
            make_list(std::move(names))
        };
        lambda_form.insert(lambda_form.end(), form.begin() + 2, form.end());

        std::vector<Datum> call{make_list(std::move(lambda_form))};
        call.insert(call.end(), initializers.begin(), initializers.end());

        //return expand(make_list(std::move(call)), depth + 1);
    }
        */
    //以上为辅助函数
    struct Expander::Impl {
        // TODO Expander: design persistent macro, definition-section and hygiene state.
    };

    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    Expander::~Expander() = default;
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

    std::optional<Datum_Utility::Datum>

    
    
    Expander::expand_top_level(const Datum_Utility::Datum&)
    {
        // TODO Expander: use impl_ to expand one datum or record a macro definition.
        throw SchemeException::Expander_Error("Expander implementation is incomplete");
    }

    void Expander::register_aliases(Frame::CompileEnv&) const
    {
        // TODO Expander: register definition-site aliases from impl_ in the compile environment.
        throw SchemeException::Expander_Error("Expander alias registration is incomplete");
    }
}
