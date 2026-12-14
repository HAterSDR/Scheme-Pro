#include "Analyzer.h"
#include "Exception.h"

#include <utility>
#include <unordered_set>

namespace AST {
    ASTNode::ASTNode(ASTNodeBase* value) : root(value) {}
    ASTNode::ASTNode(std::shared_ptr<ASTNodeBase> value) : root(std::move(value)) {}
    ASTNodeBase* ASTNode::operator->() const { return root.get(); }
    ASTNodeBase& ASTNode::operator*() const { return *root; }
    ASTNodeBase* ASTNode::get() const { return root.get(); }

    // 构造函数只保存节点内容；检查语法和名字的工作放在分析函数中
    LiteralNode::LiteralNode(Datum_Utility::Datum value) : value(std::move(value)) {}
    VariableNode::VariableNode(int depth, int index) : depth(depth), index(index) {}
    IfNode::IfNode(ASTNode test, ASTNode yes, std::optional<ASTNode> no)
        : test(std::move(test)), yes(std::move(yes)), no(std::move(no)) {}
    BeginNode::BeginNode(std::vector<ASTNode> body) : body(std::move(body)) {}
    DefineNode::DefineNode(int index, ASTNode value)
        : index(index), value(std::move(value)) {}
    SetNode::SetNode(int depth, int index, ASTNode value)
        : depth(depth), index(index), value(std::move(value)) {}
    LambdaNode::LambdaNode(std::vector<std::string> parameters,
                           std::optional<std::string> rest_parameter,
                           std::vector<ASTNode> body)
        : parameters(std::move(parameters)), rest_parameter(std::move(rest_parameter)),
          body(std::move(body)) {}
    CallNode::CallNode(ASTNode procedure, std::vector<ASTNode> args)
        : procedure(std::move(procedure)), args(std::move(args)) {}

    Evaluator::EvalResult LiteralNode::eval(Frame::Env& env, bool tail_position) const
    {
        // 直接返回保存的 value
        return value;
    }

    Evaluator::EvalResult VariableNode::eval(Frame::Env& env, bool tail_position) const
    {
        // 用 depth、index 从运行时环境取值
       return env.get(depth, index);
    }

    Evaluator::EvalResult IfNode::eval(Frame::Env& env, bool tail_position) const
    {
        //求 test，只执行选中的分支；只有 #f 为假，无 else 且为假时返回 Void
        auto result = test->eval(env, false);
        Datum_Utility::Datum value = std::get<Datum_Utility::Datum>(result.result);
        const bool is_false =
        value.getType() == Datum_Utility::Datum_Type::D_Boolean &&
        !std::static_pointer_cast<Datum_Utility::BooleanDatum>(value.base)->value;
        if(!is_false){
            return yes->eval(env, tail_position);
        }
        if (no.has_value())
            return (*no)->eval(env, tail_position);
        return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
    }

    Evaluator::EvalResult BeginNode::eval(Frame::Env& env, bool tail_position) const
    {
        // 依次执行 body，返回最后一个表达式的结果
        int i = 0;
        for(;i+1 < body.size();i++){
            body[i]->eval(env, tail_position);
        }
        auto value = std::get<Datum_Utility::Datum>(body[i]->eval(env, tail_position).result);
        return value;
    }

    Evaluator::EvalResult DefineNode::eval(Frame::Env& env, bool tail_position) const{
        //先建立 index 对应的全局槽位，再填入 value 的计算结果；返回 Void
        if (index < 0)
            throw std::logic_error("槽位非法");
        // 确保 index 对应的槽位存在。
        while (env.values.size() <= static_cast<size_t>(index)) {
            env.add(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
        }
        auto result = value->eval(env, tail_position);
        auto* datum = std::get_if<Datum_Utility::Datum>(&result.result);
        if (!datum)
            throw std::logic_error("基础求值不应返回 TailCall");
            
        env.set(0, index, *datum);
        return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
    }

    Evaluator::EvalResult SetNode::eval(Frame::Env& env, bool tail_position) const
    {
        //求右侧的值，修改 depth、index 对应的已有绑定
        auto result = std::get<Datum_Utility::Datum>(value->eval(env, tail_position).result);
        env.set(depth, index, result);
        return Evaluator::EvalResult(Datum_Utility::Datum(new Datum_Utility::VoidDatum()));
    }

    Evaluator::EvalResult LambdaNode::eval(Frame::Env& env, bool tail_position) const
    {
        //创建 ClosureProcedure，捕获当前运行时环境，此时不执行 body
        return Evaluator::EvalResult(
        Datum_Utility::Datum(new Evaluator::ClosureProcedure(
            parameters,
            rest_parameter,
            body,
            env.shared_from_this()
        ))
    );
    }

    Evaluator::EvalResult CallNode::eval(Frame::Env& env, bool tail_position) const
    {
        //求 procedure 和 args，检查并调用
        // 过程表达式求值，得到实际的过程对象。
        Datum_Utility::Datum proc = std::get<Datum_Utility::Datum>(procedure->eval(env, tail_position).result);

        // 参数表达式逐个求值，得到实参。
        std::vector<Datum_Utility::Datum> values;
        for (const auto& arg : args)
            values.push_back(std::get<Datum_Utility::Datum>(arg->eval(env, tail_position).result));
        //转换为ProcedureDatum后求出调用的函数
        //虚函数自动选择类型调用
        return Evaluator::apply(proc, values, env);
    }
}

namespace Analyzer {
    namespace {
        using Datum = Datum_Utility::Datum;
        using Form = std::vector<Datum>;
        using AST::ASTNode;

        ASTNode analyze_impl(const Datum&, Frame::CompileEnv&, bool allow_define);

        // Form 保存外层列表的全部元素，包含第 0 项关键字或过程表达式
        Form list_elements(const Datum& exp){
            //沿 cdr 收集元素；外层必须以 NIL 结束，否则报语法错误
            Form items;
            Datum cur = exp;

            while (cur.getType() == Datum_Utility::Datum_Type::D_Pair) {
                auto pair = std::static_pointer_cast<Datum_Utility::PairDatum>(cur.base);

                items.push_back(pair->value.first); 
                cur = pair->value.second;           
            }

            // 表达式的外层必须是普通列表，以 NIL 结束。
            if (cur.getType() != Datum_Utility::Datum_Type::D_NIL)
                throw SchemeException::Analyzer_Error("表达式列表必须以空表结束");

            return items;
        }

        std::pair<std::vector<std::string>, std::optional<std::string>>
        parse_formals(const Datum& formals)
        {
            // 支持 (x y)、(x . rest)、args；拒绝非符号参数和重复名字
            // 返回固定参数名列表，以及可选的剩余参数名
            std::vector<std::string> params;
            std::optional<std::string> rest;
            std::unordered_set<std::string> names;

            // 检查参数是不是符号，并检查名字是否重复
            auto read_name = [&](const Datum& datum) -> std::string {
                if (datum.getType() != Datum_Utility::Datum_Type::D_Symbol)
                throw SchemeException::Analyzer_Error("参数名必须是符号");

                auto symbol = std::static_pointer_cast<Datum_Utility::SymbolDatum>(datum.base);
                std::string name = symbol->value;

                if (names.count(name))
                throw SchemeException::Analyzer_Error("参数名重复: " + name);
                names.insert(name);
                return name;
            };

            Datum cur = formals;

            while (cur.getType() == Datum_Utility::Datum_Type::D_Pair) {
                auto pair = std::static_pointer_cast<Datum_Utility::PairDatum>(cur.base);
                params.push_back(read_name(pair->value.first));
                cur = pair->value.second;
            }

            // 空表表示没有剩余参数；符号尾部表示剩余参数名
            // 整个 formals 就是符号时，也会走到这里
            if (cur.getType() != Datum_Utility::Datum_Type::D_NIL)
                rest = read_name(cur);

            return {params, rest};
        }

        ASTNode analyze_quote(const Form& form, Frame::CompileEnv& env)
        {
            //检查恰好一个参数，直接保存原 Datum
            if(form.size() != 2)
                throw SchemeException::Analyzer_Error("引用只能有一个参数");
            return ASTNode(std::make_shared<AST::LiteralNode>(AST::LiteralNode(form[1])));
        }

        ASTNode analyze_if(const Form& form, Frame::CompileEnv& env)
        {
            //检查有 2 或 3 个参数，分析条件和各分支，创建 IfNode
            if(form.size() != 3 && form.size() != 4)
                throw SchemeException::Analyzer_Error("if 需要两个或三个参数");
            ASTNode test = analyze_impl(form[1], env, false);
            ASTNode yes = analyze_impl(form[2], env, false);
            std::optional<ASTNode> no;
            if(form.size() == 4)
                no = analyze_impl(form[3], env, false);
            return ASTNode(std::make_shared<AST::IfNode>(test, yes, no));
        }

        ASTNode analyze_begin(const Form& form, Frame::CompileEnv& env,bool allow_define)
        {
            //至少有一个表达式，依次分析并创建 BeginNode
            if(form.size() < 2)
                throw SchemeException::Analyzer_Error("begin 需要至少一个参数");
            std::vector<ASTNode> body;
            for (int i = 1; i < form.size(); ++i) {
                body.push_back(analyze_impl(form[i], env, allow_define));
            }
            return ASTNode(std::make_shared<AST::BeginNode>(body));
        }

        ASTNode analyze_define(const Form& form, Frame::CompileEnv& env, bool allow_define)
        {
            // 只允许顶层定义，不允许重名，支持变量定义和函数定义
            // 分析右侧前用 add 预留名字；分析失败时用 remove_last 撤销
            if(!allow_define || !env.is_global())
                throw SchemeException::Analyzer_Error("define 只能在顶层进行");

            if(form.size() < 3) 
                throw SchemeException::Analyzer_Error("define 变量或表达式缺失");
            
            Datum target = form[1];
            const bool is_function = (target.getType() ==  Datum_Utility:: Datum_Type::D_Pair);
            if(is_function){
                auto pair = std::static_pointer_cast<Datum_Utility::PairDatum>(target.base);
                target = pair->value.first;
            } else if (form.size() != 3){
                throw SchemeException::Analyzer_Error("变量定义只能有一个表达式");
            }

            if (target.getType() != Datum_Utility::Datum_Type::D_Symbol)
                throw SchemeException::Analyzer_Error("定义名称必须是符号");
            
            std::string name = std::static_pointer_cast<Datum_Utility::SymbolDatum>(target.base)->value;
            //检查重名
            for (const auto& old : env.local_vars) {
                if (old == name)
                    throw SchemeException::Analyzer_Error("重复定义: " + name);
            }
            int index = env.add(name).second;
            try{
                if (!is_function) {
                    ASTNode value = analyze_impl(form[2], env, false);
                    return ASTNode(
                        std::make_shared<AST::DefineNode>(index, value));
                }
                //如果是函数简写
                auto head = std::static_pointer_cast<Datum_Utility::PairDatum>(form[1].base);
                //返回列表中的参数
                auto [params, rest] = parse_formals(head->value.second);

                // 固定参数和剩余参数的槽位顺序，要与闭包调用时一致。
                auto names = params;
                if (rest) names.push_back(*rest);
                Frame::CompileEnv local(&env, names);

                std::vector<ASTNode> body;
                for (size_t i = 2; i < form.size(); ++i)
                    body.push_back(analyze_impl(form[i], local, false));

                ASTNode value(std::make_shared<AST::LambdaNode>(
                    params, rest, body));

                return ASTNode(std::make_shared<AST::DefineNode>(index, value));
            }catch(...){
                env.remove_last();
                throw;
            }
        }

        ASTNode analyze_set(const Form& form, Frame::CompileEnv& env)
        {
            //检查名字和右侧表达式，resolve 确认绑定存在，再创建 SetNode。
            if(form.size() != 3)
                throw SchemeException::Analyzer_Error(
            "set! 需要变量名和一个值表达式");
            if (form[1].getType() != Datum_Utility::Datum_Type::D_Symbol)
                throw SchemeException::Analyzer_Error("set! 的目标必须是变量名");
            auto symbol = std::static_pointer_cast<Datum_Utility::SymbolDatum>(form[1].base);
            //查找变量对应位置
            auto [depth, index] = env.resolve(symbol->value);
            if (depth < 0)
                throw SchemeException::Analyzer_Error("set! 使用了未绑定的变量: " + symbol->value);
            ASTNode value = analyze_impl(form[2], env, false);
            return ASTNode(std::make_shared<AST::SetNode>(depth, index, value));
        }

        ASTNode analyze_lambda(const Form& form, Frame::CompileEnv& env)
        {
            // 解析参数，固定参数后追加剩余参数，建立子 CompileEnv 分析非空过程体。
            // AST 只保存参数名和过程体节点，不保存局部 CompileEnv 的地址。
            if (form.size() < 3)
                throw SchemeException::Analyzer_Error("lambda 缺少参数表或过程体");
            auto [params, rest] = parse_formals(form[1]);
            auto names = params;
            if (rest) names.push_back(*rest);
            Frame::CompileEnv local(&env, names);
            std::vector<ASTNode> body;
            for (size_t i = 2; i < form.size(); ++i)
            body.push_back(analyze_impl(form[i], local, false));

            return ASTNode(std::make_shared<AST::LambdaNode>(params, rest, body));
        }

        ASTNode analyze_call(const Form& form, Frame::CompileEnv& env)
        {
            // 分析第 0 项过程表达式及其余实参表达式，创建 CallNode。
            // 是否可调用、实参个数及类型是否正确，留到运行时检查。
            if(form.empty())
                throw SchemeException::Analyzer_Error("缺少过程表达式");
            auto proc = analyze_impl(form[0], env, false);
            std::vector<ASTNode> args;
            for(int i = 1;i < form.size();i++)
                args.push_back(analyze_impl(form[i], env, false));
            
            return ASTNode(std::make_shared<AST::CallNode>(proc, args));
        }

        ASTNode analyze_pair(const Datum& exp, Frame::CompileEnv& env, bool allow_define)
        {
            //list_elements 拆外层列表；首项是核心关键字时调用对应分析函数
            //否则走 analyze_call
            //let、cond、and 等由 Expander 先展开
            Form form = list_elements(exp);

            if (form.empty())
                throw SchemeException::Analyzer_Error("空表不能作为表达式");

            // 特殊形式的名字必须是符号；其他首项也可能是表达式，
            if (form[0].getType() == Datum_Utility::Datum_Type::D_Symbol) {
                const auto symbol = std::static_pointer_cast<Datum_Utility::SymbolDatum>(form[0].base);
                const std::string& name = symbol->value;

                if (name == "quote")  return analyze_quote(form, env);
                if (name == "if")     return analyze_if(form, env);
                if (name == "begin")  return analyze_begin(form, env,allow_define);
                if (name == "define") return analyze_define(form, env, allow_define);
                if (name == "set!")   return analyze_set(form, env);
                if (name == "lambda") return analyze_lambda(form, env);
            }

            return analyze_call(form, env);
        }

        ASTNode analyze_impl(const Datum& exp, Frame::CompileEnv& env, bool allow_define)
        {
            switch (exp.getType()) {
                case Datum_Utility::Datum_Type::D_Boolean:
                case Datum_Utility::Datum_Type::D_Character:
                case Datum_Utility::Datum_Type::D_Integer:
                case Datum_Utility::Datum_Type::D_Rational:
                case Datum_Utility::Datum_Type::D_String:
                    return ASTNode(std::make_shared<AST::LiteralNode>(exp));
                case Datum_Utility::Datum_Type::D_Symbol: {
                    const auto symbol = std::static_pointer_cast<Datum_Utility::SymbolDatum>(exp.base);
                    auto [depth, index] = env.resolve(symbol->value);
                    if (depth < 0)
                        throw SchemeException::Analyzer_Error("使用了未绑定的变量:  " + symbol->value);
                    return ASTNode(std::make_shared<AST::VariableNode>(depth, index));
                }
                case Datum_Utility::Datum_Type::D_Pair:
                    return analyze_pair(exp, env, allow_define);
                default:
                    throw SchemeException::Analyzer_Error("无法单独分析该类型");
            }
        }
    }

    AST::ASTNode analyze(const Datum_Utility::Datum& exp, Frame::CompileEnv& env)
    {
        const size_t old_size = env.local_vars.size();
        try {
            return analyze_impl(exp, env, env.is_global());
        } catch (...) {
            env.local_vars.resize(old_size);
            throw;
        }
    }
}
