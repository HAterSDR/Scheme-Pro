#include "Expander.h"
#include "Exception.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Expander {
    // 为实现内部使用的 Datum 类型设置简短别名
    using Datum = Datum_Utility::Datum;
    using PairDatum = Datum_Utility::PairDatum;
    using DatumType = Datum_Utility::Datum_Type;
    // 记录每一层省略号中的重复项下标
    using RepeatPath = std::vector<std::size_t>;

    // 按名称创建符号 Datum
    Datum symbol(const std::string& name) {
        return Datum(new Datum_Utility::SymbolDatum(name));
    }

    // 获取进程内共享的空表 Datum
    Datum nil() {
        return Datum_Utility::NilAccessor::nil_datum();
    }

    // 从后向前连接 Pair，并使用 tail 作为最后一个 cdr
    Datum make_list(std::vector<Datum> items, Datum tail) {
        for (auto it = items.rbegin(); it != items.rend(); ++it)
            tail = Datum(new PairDatum(std::make_pair(*it, tail)));
        return tail;
    }

    // 构造以空表结束的 proper list
    Datum make_list(std::vector<Datum> items) {
        return make_list(std::move(items), nil());
    }
    // 检查 Datum 是否为指定名称的符号
    bool is_symbol(const Datum& value, const std::string& name) {
        if (value.getType() != DatumType::D_Symbol)
            return false;
        return std::static_pointer_cast<Datum_Utility::SymbolDatum>(
            value.base)->value == name;
    }

    // 检查 Datum 是否为任意符号
    bool is_symbol(const Datum& value){
        return value.getType() == DatumType::D_Symbol;
    }

    // 存放 Pair 链拆出的元素及最终未拆开的尾部
    struct PairSequence {
        // Pair 链中的 car 项，保持原有顺序
        std::vector<Datum> elements;
        // proper list 的尾部是空表，dotted pair 的尾部是其 tail datum
        Datum tail;
    };
    //将 pair 分解为tail和vector<Datum>
    PairSequence decompose_pairs(const Datum& datum) {
        PairSequence result{{}, datum};
        while (result.tail.getType() == DatumType::D_Pair) {
            const auto pair =
                std::static_pointer_cast<PairDatum>(result.tail.base);
            result.elements.push_back(pair->value.first);
            result.tail = pair->value.second;
        }

        return result;
    }
    // 仅在 Pair 链以空表结束时，将 datum 转成 proper list 向量
    std::optional<std::vector<Datum>> proper_list(const Datum& datum) {
        PairSequence sequence = decompose_pairs(datum);
        if (sequence.tail.getType() != DatumType::D_NIL) {
            return std::nullopt;
        }
        return std::move(sequence.elements);
    }

    //变量则返回变量名，其他情况返回字符串
    const std::string& string_or_symbol_value(const Datum& datum) {
        if (datum.getType() == DatumType::D_Symbol) {
            return std::static_pointer_cast<Datum_Utility::SymbolDatum>(datum.base)->value;
        }
        return std::static_pointer_cast<Datum_Utility::StringDatum>(datum.base)->value;
    }

    //判断两个datum是否相等，与equal?逻辑一致
    bool datum_equal(const Datum& left, const Datum& right) {
        if (left.getType() != right.getType()) {
            return false;
        }

        switch (left.getType()) {
            case DatumType::D_Boolean:
                return std::static_pointer_cast<Datum_Utility::BooleanDatum>(
                           left.base)->value ==
                       std::static_pointer_cast<Datum_Utility::BooleanDatum>(
                           right.base)->value;

            case DatumType::D_Integer:
                return std::static_pointer_cast<Datum_Utility::IntegerDatum>(
                           left.base)->value ==
                       std::static_pointer_cast<Datum_Utility::IntegerDatum>(
                           right.base)->value;

            case DatumType::D_Rational:
                return std::static_pointer_cast<
                           Datum_Utility::RationalNumberDatum>(left.base)->value ==
                       std::static_pointer_cast<
                           Datum_Utility::RationalNumberDatum>(right.base)->value;

            case DatumType::D_Character:
                return std::static_pointer_cast<Datum_Utility::CharacterDatum>(
                           left.base)->value ==
                       std::static_pointer_cast<Datum_Utility::CharacterDatum>(
                           right.base)->value;

            case DatumType::D_String:
            case DatumType::D_Symbol:
                return string_or_symbol_value(left) ==
                       string_or_symbol_value(right);

            case DatumType::D_NIL:
                return true;

            case DatumType::D_Pair: {
                const auto a =
                    std::static_pointer_cast<PairDatum>(left.base)->value;
                const auto b =
                    std::static_pointer_cast<PairDatum>(right.base)->value;
                return datum_equal(a.first, b.first) &&
                       datum_equal(a.second, b.second);
            }

            default:
                return left.base == right.base;
        }
    }
    // 判断名称是否是特殊语法或宏模板标记
    bool is_syntax_name(const std::string& name) {
        static const std::unordered_set<std::string> names{
            "quote", "if", "begin", "define", "set!", "lambda",
            "let", "letrec", "cond", "and", "or", "define-syntax",
            "syntax-rules", "else", "=>", "..."
        };
        return names.count(name) >= 1;
    }

    // 以上是 Datum 和语法名称辅助函数


    // 保存跨顶层 datum 的宏规则、名称别名和展开状态
    struct Expander::Impl {
        // 保存 syntax-rules 中一条模式及其对应模板
        struct Rule {
            //pattern 记录要匹配的输入形状
            //templ 记录匹配成功后用来生成展开结果的模板
            Datum pattern;
            Datum templ;
        };

        // 保存一个宏的字面标识符和有序规则
        struct Macro {
            //literals 记录规则里的字面标识符。它们按名字匹配，不作为普通模式变量捕获
            //rules 就是这个宏的规则列表
            std::vector<std::string> literals;
            std::vector<Rule> rules; // 保留源码顺序，依次尝试
        };
        // 保存一个模式变量在不同省略号路径上的捕获值
        struct Capture {
            //表示一个模式变量捕获了哪些输入语法
            //depth表示当前深度，values 路径中的每个数字表示对应重复层的第几项
            std::size_t depth = 0;
            std::map<RepeatPath, Datum> values;
        };

        // 模式变量名称到捕获记录的映射
        using Captures = std::unordered_map<std::string, Capture>;
        // 一个模板展开期间自由名称到内部唯一名称的映射
        using RenameMap = std::unordered_map<std::string, std::string>;

        // 宏名称到定义内容的映射
        std::unordered_map<std::string, Macro> macros;
        // 模板内部唯一名称到宏定义处名称的映射
        std::unordered_map<std::string, std::string> aliases;
        // 本轮输入和生成结果中已经出现的名称
        std::unordered_set<std::string> used_names;
        // 生成内部名称时使用的递增编号
        long long next_id = 0;
        // 首个普通顶层表达式之前仍允许定义宏
        bool definition_section = true;

        // 判断 datum 是否为省略号标记
        static bool is_ellipsis(const Datum& datum) {
            // 对应 syntax-rules 中表示重复的标记
            return is_symbol(datum, "...");
        }

        // 判断名称是否为当前宏名或 literal 列表里的字面标识符
        bool is_literal(const std::string& name,const std::string& macro_name,const Macro& macro) const {
            // 宏调用模式中的首个名称固定匹配当前宏自身
            if (name == macro_name) {
                return true;
            }
            // 其余 literal 按符号名称在 literal 列表中查找
            return std::find(macro.literals.begin(),macro.literals.end(),name) != macro.literals.end();
        }
        // 遍历输入 Datum 树并收集所有符号名
        void collect_input_names(const Datum& datum) {
            if (is_symbol(datum)) {
                // 符号本身是叶子，登记后即可结束
                used_names.insert(string_or_symbol_value(datum));
                return;
            }
            if (datum.getType() != DatumType::D_Pair) {
                return;
            }

            // 遍历 Pair 的 car 和 cdr，收集整棵语法树中的名字
            const auto pair = std::static_pointer_cast<PairDatum>(datum.base)->value;
            collect_input_names(pair.first);
            collect_input_names(pair.second);
        }
        // 为 cond、or 等展开形式生成不会与输入冲突的变量名
        std::string fresh_name(const std::string& original) {
            while(true) {
                // 编号加原名构成候选内部名称
                const std::string candidate =
                    "__scheme_macro_" + std::to_string(next_id) +
                    "_" + original;
                next_id++;
                // 只有成功插入集合的候选名才是未使用名称
                if (used_names.insert(candidate).second) {
                    return candidate;
                }
            }
        }
        // 找出模式变量并记录变量所在的省略号嵌套深度
        void collect_pattern_variables(const Datum& pattern, std::size_t depth, const std::string& macro_name, const Macro& macro, Captures& captures) const {
            if (is_symbol(pattern)) {
                const std::string& name = string_or_symbol_value(pattern);
                // 下划线、省略号和字面标识符都不是捕获变量
                if (name == "_" || name == "..." || is_literal(name, macro_name, macro)) return;
                // 重复使用的模式变量必须始终处于同一重复深度
                auto [it, inserted] = captures.try_emplace(name);
                if (inserted) {
                    it->second.depth = depth;
                } else if (it->second.depth != depth) {
                    throw SchemeException::Expander_Error("同一模式变量不能出现在不同的省略号深度: " + name);
                }
                return;
            }
            // 原子常量和字符串不是模式变量
            if (pattern.getType() != DatumType::D_Pair) {
                return;
            }
            PairSequence sequence = decompose_pairs(pattern);
            // 如果某个列表元素后紧跟 ...，该元素内部变量的深度加一
            for (std::size_t i = 0; i < sequence.elements.size(); ++i) {
                // 检查列表元素后是否紧跟省略号标记
                const bool repeated = i + 1 < sequence.elements.size() &&
                is_ellipsis(sequence.elements[i + 1]);

                collect_pattern_variables(sequence.elements[i], depth + (repeated ? 1U : 0U), macro_name, macro, captures);
                if (repeated) {
                    ++i;
                }
            }
            // dotted pattern 的尾部也可能包含变量
            collect_pattern_variables(sequence.tail, depth, macro_name, macro, captures);
    }
        // 将 pattern 与 input 递归匹配，并把变量捕获写入 captures
        bool match_pattern(const Datum& pattern, const Datum& input, const std::string& macro_name, const Macro& macro, const RepeatPath& path, Captures& captures) const {
            if (is_symbol(pattern)) {
                const std::string& name = string_or_symbol_value(pattern);

                // 下划线匹配任意单个输入 datum，但不保存捕获值
                if (name == "_") {
                    return true;
                }
                // 单独出现的省略号不是普通模式变量
                if (name == "...") {
                    return false;
                }
                if (is_literal(name, macro_name, macro)) {
                    // 当前项目按符号名称匹配 literal
                    return is_symbol(input) && string_or_symbol_value(input) == name;
                }

                // 普通模式变量必须在当前省略号深度捕获
                auto found = captures.find(name);
                if (found == captures.end() ||
                    found->second.depth != path.size()) {
                    return false;
                }

                auto [value, inserted] =
                    found->second.values.emplace(path, input);
                // 同一变量再次出现时必须匹配到相同 datum
                return inserted || datum_equal(value->second, input);
            }

            // 不同 Datum 类型不可能匹配同一个模式位置
            if (pattern.getType() != input.getType()) {
                return false;
            }

            if (pattern.getType() != DatumType::D_Pair) {
                // 非 Pair datum 只能按字面值匹配
                return datum_equal(pattern, input);
            }

            // 分别拆开模式和输入，以便匹配 proper list 与 dotted tail
            PairSequence patterns = decompose_pairs(pattern);
            PairSequence inputs = decompose_pairs(input);

            std::function<bool(std::size_t, std::size_t, Captures&)>
                match_sequence;

            match_sequence = [&](std::size_t pi, std::size_t di, Captures& current) -> bool {
                // 所有模式元素匹配完成后，输入元素也必须恰好用完
                if (pi == patterns.elements.size()) {
                    return di == inputs.elements.size() && match_pattern(patterns.tail, inputs.tail,macro_name, macro, path, current);
                }

                // 判断当前模式元素是单次匹配还是重复匹配
                const bool repeated =
                    pi + 1 < patterns.elements.size() &&
                    is_ellipsis(patterns.elements[pi + 1]);

                if (!repeated) {
                    // 普通模式元素消耗一个输入元素
                    if (di >= inputs.elements.size()) {
                        return false;
                    }

                    // 在副本捕获表中试探，失败时保留当前分支状态
                    Captures next = current;
                    if (!match_pattern(patterns.elements[pi], inputs.elements[di], macro_name, macro, path, next)) {
                        return false;
                    }

                    if (!match_sequence(pi + 1, di + 1, next)) {
                        return false;
                    }

                    // 后续模式也成功后才提交这次试探产生的捕获
                    current = std::move(next);
                    return true;
                }

                // 从最长匹配开始尝试，并为后续固定模式保留回溯空间
                const std::size_t remaining = inputs.elements.size() - di;

                for (std::size_t n = remaining + 1; n > 0; --n) {
                    // 先尝试较长重复片段，递归失败后再缩短重复数
                    const std::size_t repetitions = n - 1;
                    // 每一种重复次数都用独立捕获副本尝试
                    Captures next = current;
                    bool matched = true;

                    for (std::size_t k = 0; k < repetitions; ++k) {
                        // 路径末尾记录当前重复层的元素下标
                        RepeatPath nested_path = path;
                        nested_path.push_back(k);

                        if (!match_pattern(patterns.elements[pi], inputs.elements[di + k], macro_name, macro, nested_path, next)) {
                            matched = false;
                            break;
                        }
                    }

                    if (matched && match_sequence(pi + 2, di + repetitions, next)) {
                        current = std::move(next);
                        return true;
                    }
                }

                return false;
            };

        return match_sequence(0, 0, captures);
    }
        // 收集模板片段中引用到的捕获变量，以推导省略号重复次数
        void collect_template_variables(const Datum& templ, const Captures& captures, std::unordered_set<std::string>& names) const {
            if (is_symbol(templ)) {
                const std::string& name = string_or_symbol_value(templ);
                if (captures.count(name)) {
                    names.insert(name);
                }
                return;
            }

            // 非 Pair 项不含更深层的模板变量
            if (templ.getType() != DatumType::D_Pair) {
                return;
            }

            const auto pair = std::static_pointer_cast<PairDatum>(templ.base)->value;
            // 递归检查 Pair 两侧，兼容嵌套列表和 dotted template
            collect_template_variables(pair.first, captures, names);
            collect_template_variables(pair.second, captures, names);
        }

        // 根据当前路径下模式变量的捕获索引计算 ... 的重复次数
        std::size_t repetition_count(const Datum& repeated_template, const RepeatPath& path, const Captures& captures) const {
            std::unordered_set<std::string> variables;
            collect_template_variables(repeated_template, captures, variables);

            // 没有模式变量时无法推导省略号应重复几次
            if (variables.empty()) {
                throw SchemeException::Expander_Error("模板中的 ... 必须包含至少一个模式变量");
            }

            std::optional<std::size_t> expected;

            for (const std::string& name : variables) {
                const Capture& capture = captures.at(name);
                // 外层变量不决定更深一层省略号的长度
                if (capture.depth <= path.size())  continue;
                std::unordered_set<std::size_t> indices;
                // 仅统计前缀路径与当前重复路径相同的捕获项
                for (const auto& [key, value] : capture.values) {
                    (void)value;
                    if (key.size() > path.size() &&
                        std::equal(path.begin(), path.end(), key.begin())) {
                        indices.insert(key[path.size()]);
                    }
                }

                // 捕获下标从零开始且连续，其最大值加一就是重复次数
                const std::size_t count = indices.empty() ? 0 : (*std::max_element(indices.begin(), indices.end()) + 1);

                if (indices.size() != count) {
                    throw SchemeException::Expander_Error("省略号捕获下标不连续");
                }
                if (expected && *expected != count) {
                    throw SchemeException::Expander_Error("同一省略号中的模式变量重复次数不一致");
                }
                // 多个重复变量必须具有相同的捕获次数
                expected = count;
            }

            // 当前模板层必须找到一个处于更深重复层的捕获变量
            if (!expected) {
                throw SchemeException::Expander_Error("模板省略号没有对应层级的模式变量");
            }
            return *expected;
        }

        // 用模式捕获替换模板变量，并重命名模板自由标识符
        Datum expand_template(const Datum& templ, const Captures& captures,RenameMap& renamed, const RepeatPath& path, bool quoted) {
            if (is_symbol(templ)) {
                const std::string& name = string_or_symbol_value(templ);
                const auto capture = captures.find(name);

                // 捕获到的语法片段原样替换，不进行模板名称改写
                if (capture != captures.end()) {
                    // 捕获变量必须位于与当前重复路径兼容的模板位置
                    if (capture->second.depth > path.size()) {
                        throw SchemeException::Expander_Error("模板变量缺少对应的 ...: " + name);
                    }

                    RepeatPath key;
                    // 截取捕获变量自身深度对应的路径作为查找键
                    for (std::size_t i = 0; i < capture->second.depth; ++i) {
                        key.push_back(path[i]);
                    }

                    const auto value = capture->second.values.find(key);
                    if (value == capture->second.values.end()) {
                        throw SchemeException::Expander_Error("模板变量在当前重复路径中没有匹配值: " + name);
                    }
                    return value->second;
                }

                if (name == "...") {
                    throw SchemeException::Expander_Error("模板中的 ... 没有对应的重复模式");
                }

                if (quoted || is_syntax_name(name) || macros.count(name)) {
                    // quote 数据、语法名称和宏名保留原样
                    return templ;
                }

                // 同名模板自由标识符共用内部唯一名称，并登记定义处 alias
                auto [it, inserted] = renamed.try_emplace(name);
                if (inserted) {
                    const std::string internal = fresh_name(name);
                    it->second = internal;
                    aliases.insert_or_assign(internal, name);
                }
                // 返回重命名后的宏模板符号
                return symbol(it->second);
            }

            // 原子模板常量直接返回，无需递归代入
            if (templ.getType() != DatumType::D_Pair) {
                return templ;
            }

            // 识别 quote 形式，阻止其数据内容被卫生性改名
            PairSequence sequence = decompose_pairs(templ);
            const bool quoted_children = quoted ||
            (!sequence.elements.empty() &&
             is_symbol(sequence.elements.front(), "quote"));

            // 逐项生成 Pair 元素，遇到模板省略号时展开多份
            std::vector<Datum> expanded;
            for (std::size_t i = 0; i < sequence.elements.size(); ++i) {
                // 模板元素后跟 ... 时按捕获次数重复展开该元素
                if (i + 1 < sequence.elements.size() &&
                    is_ellipsis(sequence.elements[i + 1])) {
                    // 由模板片段中的捕获路径确定要复制多少次
                    const std::size_t count = repetition_count(sequence.elements[i], path, captures);

                    for (std::size_t k = 0; k < count; ++k) {
                        // 为每次复制追加当前重复下标
                        RepeatPath nested_path = path;
                        nested_path.push_back(k);
                        expanded.push_back(expand_template(
                            sequence.elements[i], captures, renamed,
                            nested_path, quoted_children));
                    }
                    ++i;
                } else {
                    // 不在省略号后的模板元素只展开一次
                    expanded.push_back(expand_template(
                        sequence.elements[i], captures, renamed,
                        path, quoted_children));
                }
            }

            // dotted template 的尾部也要代入捕获并应用重命名
            Datum tail = expand_template(
                sequence.tail, captures, renamed, path, quoted_children);

            return make_list(std::move(expanded), std::move(tail));
        }

    // 按规则顺序匹配一次宏调用，并返回第一个匹配规则的模板结果
    Datum apply_macro(const std::string& name, const Macro& macro, const std::vector<Datum>& invocation) {
        // pattern 首项包含宏名，因此将完整调用重建为列表
        const Datum input = make_list(invocation);

        for (const Rule& rule : macro.rules) {
            // 每条规则各自维护捕获，失败规则的捕获不会泄漏到下一条
            Captures captures;
            collect_pattern_variables(rule.pattern, 0, name, macro, captures);

            RepeatPath path;
            // 当前规则匹配失败时继续尝试下一条规则
            if (!match_pattern(rule.pattern, input, name, macro, path, captures)) {
                continue;
            }

            // 成功规则建立独立的模板自由标识符重命名表
            RenameMap renamed;
            return expand_template(rule.templ, captures, renamed, path, false);
        }

        throw SchemeException::Expander_Error(
            "没有 syntax-rules 规则匹配宏调用: " + name);
    }
    // 将普通 let 改写为匿名过程调用
    Datum expand_let(const std::vector<Datum>& form,std::size_t depth) {
        // let 需要绑定列表和至少一个过程体表达式
        if (form.size() < 3) {
            throw SchemeException::Expander_Error(
                "let 缺少绑定列表或过程体");
        }

        // 解析 proper list 形式的绑定列表
        auto bindings = proper_list(form[1]);
        if (!bindings) {
            throw SchemeException::Expander_Error("let 绑定列表必须是 proper list");
        }

        // 分别保存 lambda 形参和过程调用实参
        std::vector<Datum> names;
        std::vector<Datum> initializers;
        std::unordered_set<std::string> seen;

        // 依次验证每个绑定并收集名称与初始化式
        for (const Datum& binding : *bindings) {
            auto parts = proper_list(binding);
            if (!parts || parts->size() != 2 || !is_symbol((*parts)[0])) {
                throw SchemeException::Expander_Error("let 绑定必须是 (变量名 初始化式)");
            }

            // let 的同一层名称不能重复
            const std::string& name = string_or_symbol_value((*parts)[0]);
            if (!seen.insert(name).second) {
                throw SchemeException::Expander_Error("let 中变量名不能重复: " + name);
            }

            names.push_back((*parts)[0]);
            initializers.push_back((*parts)[1]);
        }

        // 绑定名称成为 lambda 形参，原过程体成为 lambda 的 body
        std::vector<Datum> lambda_form{symbol("lambda"), make_list(std::move(names))};
        lambda_form.insert(lambda_form.end(), form.begin() + 2, form.end());

        // 将 lambda 放在调用位置，再追加各个初始化式
        std::vector<Datum> call{make_list(std::move(lambda_form))};
        call.insert(call.end(), initializers.begin(), initializers.end());

        // 对生成的核心表达式继续展开其中的嵌套派生形式
        return expand(make_list(std::move(call)), depth + 1);
    }

    // 将 letrec 改写成先建立占位绑定、再执行赋值和过程体的 let
    Datum expand_letrec(const std::vector<Datum>& form,std::size_t depth) {
        // letrec 必须包含绑定列表和过程体
        if (form.size() < 3) {
            throw SchemeException::Expander_Error("letrec 缺少绑定列表或过程体");
        }

        // 绑定列表必须是 proper list
        auto bindings = proper_list(form[1]);
        if (!bindings) {
            throw SchemeException::Expander_Error("letrec 绑定列表必须是 proper list");
        }

        // 占位绑定和赋值形式保持与输入相同的顺序
        std::vector<Datum> placeholders;
        std::vector<Datum> assignments;
        std::unordered_set<std::string> seen;

        // 检查绑定形状和名称唯一性
        for (const Datum& binding : *bindings) {
            auto parts = proper_list(binding);
            if (!parts || parts->size() != 2 || !is_symbol((*parts)[0])) {
                throw SchemeException::Expander_Error("letrec 绑定必须是 (变量名 初始化式)");
            }

            // 每个名称之后都用于对应的占位绑定和赋值形式
            const std::string& name = string_or_symbol_value((*parts)[0]);
            if (!seen.insert(name).second) {
                throw SchemeException::Expander_Error("letrec 中变量名不能重复: " + name);
            }

            // 预先绑定 #f，使所有递归名称对初始化式可见
            placeholders.push_back(make_list({
                (*parts)[0],
                Datum(new Datum_Utility::BooleanDatum(false))
            }));
            // 初始化表达式在 let 占位环境建立后通过 set! 求值
            assignments.push_back(make_list({
                symbol("set!"), (*parts)[0], (*parts)[1]
            }));
        }

        // 构造含全部占位绑定的普通 let
        std::vector<Datum> let_form{symbol("let"),make_list(std::move(placeholders))
        };
        // 在占位绑定之后按序加入初始化赋值
        let_form.insert(
            let_form.end(), assignments.begin(), assignments.end());
        // 最后附加原过程体
        let_form.insert(
            let_form.end(), form.begin() + 2, form.end());

        // 继续展开生成的 let 及其过程体
        return expand(make_list(std::move(let_form)), depth + 1);
    }

    // 将 and/or 转换成保留短路行为和原始返回值的 if 结构
    Datum expand_and_or(const std::vector<Datum>& form, bool is_and,std::size_t depth) {
        // form[0] 是关键字，其余元素都是操作数
        const std::size_t operand_count = form.size() - 1;

        // 空 and 为真，空 or 为假
        if (operand_count == 0) {
            return Datum(new Datum_Utility::BooleanDatum(is_and));
        }
        // 单个操作数本身就是结果
        if (operand_count == 1) {
            return expand(form[1], depth + 1);
        }

        // 剩余操作数保留同一逻辑形式以递归实现短路
        std::vector<Datum> rest{symbol(is_and ? "and" : "or")};
        rest.insert(rest.end(), form.begin() + 2, form.end());
        Datum rest_expression = make_list(std::move(rest));

        if (is_and) {
            // and 只有当前值为真时才继续计算后续操作数
            return expand(make_list({
                symbol("if"),
                form[1],
                rest_expression,
                Datum(new Datum_Utility::BooleanDatum(false))
            }), depth + 1);
        }

        // or 先把当前值绑定一次，避免真值操作数被重复求值
        const std::string temporary_name = fresh_name("or_value");
        Datum temporary = symbol(temporary_name);
        Datum inner_if = make_list({
            symbol("if"), temporary, temporary, rest_expression
        });
        Datum let_form = make_list({
            symbol("let"),
            make_list({make_list({temporary, form[1]})}),
            inner_if
        });

        // 展开临时 let 和递归 or
        return expand(let_form, depth + 1);
    }

    // 将 cond 的各类分支转换为 if、begin 和 let
    Datum expand_cond(const std::vector<Datum>& form, std::size_t depth) {
        // 没有分支时转换为返回 Void 的 if
        if (form.size() == 1) {
            const Datum false_value(
                new Datum_Utility::BooleanDatum(false));
            return make_list({
                symbol("if"), false_value, false_value
            });
        }

        // 每次递归只处理第一条分支，其余分支留给 alternate
        auto clause = proper_list(form[1]);
        if (!clause || clause->empty()) {
            throw SchemeException::Expander_Error("cond 分支必须是非空 proper list");
        }

        // else 仅可出现在最后一条分支
        const bool has_more = form.size() > 2;

        if (is_symbol((*clause)[0], "else")) {
            if (has_more || clause->size() < 2) {
                throw SchemeException::Expander_Error("cond 的 else 必须是最后一个分支且至少有一个表达式");
            }

            // else 分支的表达式顺序由 begin 保持
            std::vector<Datum> begin_form{symbol("begin")};
            begin_form.insert(
                begin_form.end(), clause->begin() + 1, clause->end());
            return expand(make_list(std::move(begin_form)), depth + 1);
        }

        // 其余分支构成测试失败时的备用 cond
        std::vector<Datum> rest{symbol("cond")};
        rest.insert(rest.end(), form.begin() + 2, form.end());
        Datum alternate = make_list(std::move(rest));

        if (clause->size() == 1) {
            // test-only 分支用临时变量保证测试只求值一次
            Datum temporary = symbol(fresh_name("cond_value"));
            Datum inner_if = make_list({
                symbol("if"), temporary, temporary, alternate
            });
            return expand(make_list({
                symbol("let"),
                make_list({make_list({temporary, (*clause)[0]})}),
                inner_if
            }), depth + 1);
        }

        if (clause->size() >= 2 && is_symbol((*clause)[1], "=>")) {
            // => 分支必须恰好提供一个接收过程
            if (clause->size() != 3) {
                throw SchemeException::Expander_Error(
                    "cond 的 => 分支必须是 (test => receiver)");
            }

            // 仅在测试值为真时调用接收过程，且测试表达式只求值一次
            Datum temporary = symbol(fresh_name("cond_value"));
            Datum receiver_call = make_list({(*clause)[2], temporary});
            Datum inner_if = make_list({
                symbol("if"), temporary, receiver_call, alternate
            });
            return expand(make_list({
                symbol("let"),
                make_list({make_list({temporary, (*clause)[0]})}),
                inner_if
            }), depth + 1);
        }

        // 普通分支在测试成功时按序执行全部结果表达式
        std::vector<Datum> consequent{symbol("begin")};
        consequent.insert(
            consequent.end(), clause->begin() + 1, clause->end());

        // 将当前分支改写为 if，失败时递归尝试剩余分支
        return expand(make_list({
            symbol("if"),
            (*clause)[0],
            make_list(std::move(consequent)),
            alternate
        }), depth + 1);
    }

    // 根据头部名称分派并展开一种派生形式
    Datum expand_derived(const std::vector<Datum>& form, std::size_t depth) {
        // 非符号头部不是已知派生形式，按普通表达式处理
        if (form.empty() || !is_symbol(form[0])) {
            return expand_sequence(form, 0, depth);
        }

        // 读取派生形式关键字并调用相应改写函数
        const std::string& head = string_or_symbol_value(form[0]);
        if (head == "let") {
            return expand_let(form, depth);
        }
        if (head == "letrec") {
            return expand_letrec(form, depth);
        }
        if (head == "cond") {
            return expand_cond(form, depth);
        }
        if (head == "and") {
            return expand_and_or(form, true, depth);
        }
        if (head == "or") {
            return expand_and_or(form, false, depth);
        }

        return expand_sequence(form, 0, depth);
    }

    // 从 first 开始递归展开表达式列表并重建 proper list
    Datum expand_sequence(const std::vector<Datum>& form,std::size_t first,std::size_t depth) {
        // 保留 first 之前的语法头部，后续元素作为表达式展开
        std::vector<Datum> result;
        result.reserve(form.size());

        for (std::size_t i = 0; i < first; ++i) {
            result.push_back(form[i]);
        }
        for (std::size_t i = first; i < form.size(); ++i) {
            result.push_back(expand(form[i], depth + 1));
        }

        return make_list(std::move(result));
    }

    // 递归展开 Pair 链，同时保留可能存在的 dotted tail
    Datum expand_pair(const Datum& input, std::size_t depth) {
        PairSequence sequence = decompose_pairs(input);

        // quote 的内容是数据，不继续递归展开
        if (!sequence.elements.empty() &&
            is_symbol(sequence.elements.front(), "quote")) {
            return input;
        }

        // 逐个展开 Pair 元素
        std::vector<Datum> expanded;
        expanded.reserve(sequence.elements.size());

        for (const Datum& item : sequence.elements) {
            expanded.push_back(expand(item, depth + 1));
        }

        // Pair tail 若仍为 Pair，则继续递归，否则按原 datum 保留
        Datum tail = sequence.tail;
        if (tail.getType() == DatumType::D_Pair) {
            tail = expand_pair(tail, depth + 1);
        }

        return make_list(std::move(expanded), std::move(tail));
    }

    // 对 lambda、define 和 set! 保留绑定语法，只展开其中的表达式
    Datum expand_core_form(const std::vector<Datum>& form,std::size_t depth) {
        if (is_symbol(form[0], "lambda") && form.size() >= 3) {
            // Lambda 形参是绑定语法，保留原样
            std::vector<Datum> result{form[0], form[1]};
            for (std::size_t i = 2; i < form.size(); ++i) {
                result.push_back(expand(form[i], depth + 1));
            }
            return make_list(std::move(result));
        }

        if (is_symbol(form[0], "define") && form.size() >= 3) {
            // 定义目标属于绑定语法，变量定义的初始化式需要展开
            std::vector<Datum> result{form[0], form[1]};

            if (is_symbol(form[1])) {
                result.push_back(expand(form[2], depth + 1));
                result.insert(result.end(), form.begin() + 3, form.end());
            } else {
                // 函数简写头部包含函数名和形参，过程体中的表达式需要展开
                for (std::size_t i = 2; i < form.size(); ++i) {
                    result.push_back(expand(form[i], depth + 1));
                }
            }

            return make_list(std::move(result));
        }

        if (is_symbol(form[0], "set!") && form.size() >= 3) {
            // set! 的目标是绑定名称，只有赋值表达式需要递归展开
            return make_list({
                form[0], form[1], expand(form[2], depth + 1)
            });
        }

        return expand_sequence(form, 0, depth);
    }

    // 递归展开一个 datum，直到它只包含核心形式和普通调用
    Datum expand(const Datum& input, std::size_t depth) {
        // 限制递归深度，检测宏无限展开或派生形式重写循环
        if (depth > 512) {
            throw SchemeException::Expander_Error("宏或派生形式展开层数过深");
        }

        // 原子 datum 无需展开
        if (input.getType() != DatumType::D_Pair) {
            return input;
        }

        // proper list 可按形式头部分派，dotted pair 保持 Pair 结构递归处理
        auto form = proper_list(input);
        if (!form) {
            return expand_pair(input, depth);
        }
        // 空表是 datum 而不是可展开的表达式
        if (form->empty()) {
            return input;
        }

        // quote 后的内容是数据，不递归展开
        if (is_symbol((*form)[0], "quote")) {
            return input;
        }
        // 宏定义只能由顶层入口处理
        if (is_symbol((*form)[0], "define-syntax")) {
            throw SchemeException::Expander_Error("define-syntax 只能直接出现在顶层 definition section");
        }

        if (is_symbol((*form)[0])) {
            // 符号头部可能对应已定义宏、派生形式或核心特殊形式
            const std::string& head = string_or_symbol_value((*form)[0]);

            // 宏先于派生形式检查，以允许用户宏递归调用并重新展开
            const auto macro = macros.find(head);
            if (macro != macros.end()) {
                return expand(
                    apply_macro(head, macro->second, *form), depth + 1);
            }

            // 派生形式改写后会在对应函数中再次进入 expand
            if (head == "let" || head == "letrec" || head == "cond" ||
                head == "and" || head == "or") {
                return expand_derived(*form, depth);
            }

            // 核心绑定形式保留名称和形参等绑定位置
            if (head == "lambda" || head == "define" || head == "set!") {
                return expand_core_form(*form, depth);
            }
        }

        // 普通过程调用：operator 与每个 operand 都作为表达式展开
        return expand_sequence(*form, 0, depth);
    }

    // 解析 define-syntax 及其 syntax-rules literal 列表和规则
    Macro define_syntax(const std::vector<Datum>& form,
                        std::string& name) {
        // 检查宏定义的外层形状和宏名称
        if (form.size() != 3 || !is_symbol(form[1])) {
            throw SchemeException::Expander_Error("define-syntax 必须是 (define-syntax name syntax-rules)");
        }

        // 取出待登记的宏名称
        name = string_or_symbol_value(form[1]);

        // syntax-rules 必须包含 literal 列表和至少一条规则
        auto syntax_rules = proper_list(form[2]);
        if (!syntax_rules || syntax_rules->size() < 3 ||
            !is_symbol((*syntax_rules)[0], "syntax-rules")) {
            throw SchemeException::Expander_Error("宏定义必须使用 syntax-rules");
        }

        // literal 列表必须是 proper list
        auto literals = proper_list((*syntax_rules)[1]);
        if (!literals) {
            throw SchemeException::Expander_Error("syntax-rules 的 literal 列表格式错误");
        }

        // literal 名称去重后保存到宏定义
        Macro macro;
        std::unordered_set<std::string> literal_names;

        // 逐项检查 literal 均为符号且名称唯一
        for (const Datum& literal : *literals) {
            if (!is_symbol(literal)) {
                throw SchemeException::Expander_Error("syntax-rules literal 必须是标识符");
            }

            const std::string& literal_name = string_or_symbol_value(literal);
            if (!literal_names.insert(literal_name).second) {
                throw SchemeException::Expander_Error("syntax-rules literal 不能重复");
            }
            macro.literals.push_back(literal_name);
        }

        // 按源码顺序解析每一条 pattern-template 规则
        for (std::size_t i = 2; i < syntax_rules->size(); ++i) {
            auto rule = proper_list((*syntax_rules)[i]);
            if (!rule || rule->size() != 2) {
                throw SchemeException::Expander_Error("syntax-rules 规则必须是 (pattern template)");
            }
            macro.rules.push_back(Rule{(*rule)[0], (*rule)[1]});
        }

        // 无规则的 syntax-rules 定义无效
        if (macro.rules.empty()) {
            throw SchemeException::Expander_Error("syntax-rules 至少需要一条规则");
        }
        return macro;
    }
    std::optional<Datum> expand_top_level(const Datum& datum) {
        used_names.clear();
        collect_input_names(datum);

        auto form = proper_list(datum);
        if (form && !form->empty() &&
            is_symbol((*form)[0], "define-syntax")) {
            if (!definition_section) {
                throw SchemeException::Expander_Error("普通顶层表达式之后不能定义宏");
            }

            std::string name;
            Macro macro = define_syntax(*form, name);
            if (macros.count(name)) {
                throw SchemeException::Expander_Error("宏不能重复定义: " + name);
            }
            macros.emplace(name, std::move(macro));
            return std::nullopt;
        }

        definition_section = false;
        return expand(datum, 0);
    }
    };

    // 创建包含独立宏表和展开状态的实现对象
    Expander::Expander() : impl_(std::make_unique<Impl>()) {}
    // 在实现文件定义析构以便使用不完整的 Impl 类型
    Expander::~Expander() = default;
    // 移动操作转移 PImpl 持有的展开状态
    Expander::Expander(Expander&&) noexcept = default;
    Expander& Expander::operator=(Expander&&) noexcept = default;

  

    // 将普通 let 转为匿名过程调用，保证绑定初始化式在新作用域外求值
    
    std::optional<Datum_Utility::Datum>
    Expander::expand_top_level(const Datum_Utility::Datum& data)
    {
        // 顶层入口负责识别宏定义并将普通 datum 送入递归展开
        return impl_->expand_top_level(data);
    }

    void Expander::register_aliases(Frame::CompileEnv& env) const
    {
        // 将宏模板自由名称的定义侧 alias 登记到 Analyzer 环境
        for (const auto& [introduced, original] : impl_->aliases) {
            env.add_alias(introduced, original);
        }
    }
}
