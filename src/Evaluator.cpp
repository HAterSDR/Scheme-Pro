#include "Evaluator.h"
#include "Analyzer.h"
#include "Exception.h"

#include <climits>
#include <iostream>
#include <numeric>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace {
    [[noreturn]] void evaluation_not_implemented()
    {
        throw std::logic_error("TODO Evaluation: evaluator is not implemented");
    }
}

namespace Evaluator {
    namespace {
        void check_count(const std::vector<Datum>& args, size_t count, const char* name){
            if (args.size() != count)
                throw SchemeException::Evaluator_Error(std::string(name) + " 参数数量错误");
        }

        Datum boolean(bool value){
            return Datum(new BooleanDatum(value));
        }

        struct Fraction { long long n, d; };

        long long checked_add(long long a, long long b){
            if ((b > 0 && a > LLONG_MAX - b) || (b < 0 && a < LLONG_MIN - b))
                throw SchemeException::Evaluator_Error("数值运算中间结果超出范围");
            return a + b;
        }

        long long checked_subtract(long long a, long long b){
            if ((b < 0 && a > LLONG_MAX + b) || (b > 0 && a < LLONG_MIN + b))
                throw SchemeException::Evaluator_Error("数值运算中间结果超出范围");
            return a - b;
        }

        long long checked_multiply(long long a, long long b){
            if (a == 0 || b == 0) return 0;
            if ((a == -1 && b == LLONG_MIN) || (b == -1 && a == LLONG_MIN))
                throw SchemeException::Evaluator_Error("数值运算中间结果超出范围");
            if (a > 0 ? (b > 0 ? a > LLONG_MAX / b : b < LLONG_MIN / a)
                      : (b > 0 ? a < LLONG_MIN / b : a < LLONG_MAX / b))
                throw SchemeException::Evaluator_Error("数值运算中间结果超出范围");
            return a * b;
        }

        Fraction number(const Datum& value){
            //将datum转化为数字
            if (value.getType() == Datum_Type::D_Integer)
                return {std::static_pointer_cast<IntegerDatum>(value.base)->value, 1};
            if (value.getType() == Datum_Type::D_Rational) {
                auto p = std::static_pointer_cast<RationalNumberDatum>(value.base)->value;
                return {p.first, p.second};
            }
            throw SchemeException::Evaluator_Error("算术参数必须是数字");
        }

        Fraction reduce(Fraction x)
        {
            //约分数字
            if (x.d == 0) 
                throw SchemeException::Evaluator_Error("除数不能为零");
            if (x.n == LLONG_MIN || x.d == LLONG_MIN)
                throw SchemeException::Evaluator_Error("数值运算中间结果超出范围");
            if (x.d < 0) { 
                x.n = -x.n; 
                x.d = -x.d; 
            }
            const long long g = std::gcd(x.n, x.d);
            return {x.n / g, x.d / g};
        }

        Datum result(Fraction x){
            //将数字转换为datum
            x = reduce(x);
            if (x.n < INT_MIN || x.n > INT_MAX || x.d > INT_MAX)
                throw SchemeException::Evaluator_Error("数值结果超出 int 范围");
            if (x.d == 1) return Datum(new IntegerDatum(static_cast<int>(x.n)));
            return Datum(new RationalNumberDatum(
                {static_cast<int>(x.n), static_cast<int>(x.d)}));
        }

        // Scheme：+
        Datum primitive_add(const std::vector<Datum>& args)
        {
            Fraction r{0, 1};
            for (const auto& arg : args) {
                Fraction x = number(arg);
                long long g = std::gcd(r.d, x.d);
                r = reduce({checked_add(checked_multiply(r.n, x.d / g),
                                        checked_multiply(x.n, r.d / g)),
                            checked_multiply(r.d, x.d / g)});
            }
            return result(r);
        }

        // Scheme：-
        Datum primitive_subtract(const std::vector<Datum>& args)
        {
            if (args.empty()) throw SchemeException::Evaluator_Error("- 至少需要一个参数");
            Fraction r = number(args[0]);
            if (args.size() == 1) r.n = -r.n;
            for (size_t i = 1; i < args.size(); ++i) {
                Fraction x = number(args[i]);
                long long g = std::gcd(r.d, x.d);
                r = reduce({checked_subtract(checked_multiply(r.n, x.d / g),
                                            checked_multiply(x.n, r.d / g)),
                            checked_multiply(r.d, x.d / g)});
            }
            return result(r);
        }

        // Scheme：*
        Datum primitive_multiply(const std::vector<Datum>& args)
        {
            Fraction r{1, 1};
            for (const auto& arg : args) {
                Fraction x = number(arg);
                r = reduce({checked_multiply(r.n, x.n), checked_multiply(r.d, x.d)});
            }
            return result(r);
        }

        // Scheme：/
        Datum primitive_divide(const std::vector<Datum>& args)
        {
            if (args.empty()) throw SchemeException::Evaluator_Error("/ 至少需要一个参数");

            Fraction r = (args.size() == 1 ? Fraction{1, 1} : number(args[0]));
            const size_t begin = (args.size() == 1 ? 0 : 1);
            for (size_t i = begin; i < args.size(); ++i) {
                Fraction x = number(args[i]);
                if (x.n == 0) throw SchemeException::Evaluator_Error("除数不能为零");
                r = reduce({checked_multiply(r.n, x.d), checked_multiply(r.d, x.n)});
            }
            return result(r);
        }

        // Scheme：=
        Datum primitive_num_equal(const std::vector<Datum>& args)
        {
            // 检查参数数量及数字类型，按数值比较整数或有理数，返回布尔 Datum
            if (args.size() < 2)
                throw SchemeException::Evaluator_Error("= 至少需要两个参数");
            for (const auto& arg : args)
                (void)number(arg);
            Fraction a = reduce(number(args[0])); 
            for(int i = 0;i < args.size();i++){
                Fraction b = reduce(number(args[i]));
                if(a.d != b.d || a.n != b.n) 
                    return Datum(std::make_shared<BooleanDatum>(false));
            } 
            return Datum(std::make_shared<BooleanDatum>(true));
        }

        // Scheme：<
        Datum primitive_less(const std::vector<Datum>& args)
        {
            // 检查参数数量及数字类型，判断数值是否依次严格递增
            if (args.size() < 2)
                throw SchemeException::Evaluator_Error("< 至少需要两个参数");
            for (const auto& arg : args)
                (void)number(arg);
            for(int i = 0;i < args.size()-1;i++){
                Fraction r = reduce(number(args[i])); 
                Fraction x = reduce(number(args[i+1]));
                if (r.n * x.d >= x.n * r.d)
                    return Datum(std::make_shared<BooleanDatum>(false));
            }
            return Datum(std::make_shared<BooleanDatum>(true));
        }

        // Scheme：>
        Datum primitive_greater(const std::vector<Datum>& args)
        {
            //检查参数数量及数字类型，判断数值是否依次严格递减
            if (args.size() < 2)
                throw SchemeException::Evaluator_Error("> 至少需要两个参数");
            for (const auto& arg : args)
                (void)number(arg);
            for(int i = 0;i < args.size()-1;i++){
                Fraction r = reduce(number(args[i])); 
                Fraction x = reduce(number(args[i+1]));
                if (r.n * x.d <= x.n * r.d)
                    return Datum(std::make_shared<BooleanDatum>(false));
            }
            return Datum(std::make_shared<BooleanDatum>(true));
        }

        // Scheme：<=
        Datum primitive_less_equal(const std::vector<Datum>& args)
        {
            // TODO：检查参数数量及数字类型，判断数值是否依次非递减
            if (args.size() < 2)
                throw SchemeException::Evaluator_Error("<= 至少需要两个参数");
            for (const auto& arg : args)
                (void)number(arg);
            for(int i = 0;i < args.size()-1;i++){
                Fraction r = reduce(number(args[i])); 
                Fraction x = reduce(number(args[i+1]));
                if (r.n * x.d > x.n * r.d)
                    return Datum(std::make_shared<BooleanDatum>(false));
            }
            return Datum(std::make_shared<BooleanDatum>(true));
        }

        // Scheme：>=
        Datum primitive_greater_equal(const std::vector<Datum>& args)
        {
            // 检查参数数量及数字类型，判断数值是否依次非递增
            if (args.size() < 2)
                throw SchemeException::Evaluator_Error(">= 至少需要两个参数");
            for (const auto& arg : args)
                (void)number(arg);
            for(int i = 0;i < args.size()-1;i++){
                Fraction r = reduce(number(args[i])); 
                Fraction x = reduce(number(args[i+1]));
                if (r.n * x.d < x.n * r.d)
                    return Datum(std::make_shared<BooleanDatum>(false));
            }
            return Datum(std::make_shared<BooleanDatum>(true));
        }

        // Scheme：cons
        Datum primitive_cons(const std::vector<Datum>& args)
        {
            // 恰好两个参数，创建 Pair；第二个参数不必是列表
            check_count(args, 2, "cons");
            return Datum(new PairDatum(std::make_pair(args[0], args[1])));
        }

        // Scheme：car
        Datum primitive_car(const std::vector<Datum>& args)
        {
            // 恰好一个 Pair 参数，返回 car；空表不是 Pair
            check_count(args, 1, "car");
            if(args[0].getType() != Datum_Type::D_Pair)
                throw SchemeException::Evaluator_Error("car 参数必须是 Pair");
            auto target = std::static_pointer_cast<Evaluator::PairDatum>(args[0].base);
            return target->value.first;
        }

        // Scheme：cdr
        Datum primitive_cdr(const std::vector<Datum>& args)
        {
            // 恰好一个 Pair 参数，返回 cdr，结果可以是任意 Datum
            check_count(args, 1, "cdr");
            if(args[0].getType() != Datum_Type::D_Pair)
                throw SchemeException::Evaluator_Error("cdr 参数必须是 Pair");
            auto target = std::static_pointer_cast<Evaluator::PairDatum>(args[0].base);
            return target->value.second;
        }

        // Scheme：list
        Datum primitive_list(const std::vector<Datum>& args)
        {
            // 接受任意数量参数，按原顺序构造以 NIL 结束的列表
            Datum rest = NilAccessor::nil_datum();
            for (int i = args.size(); i > 0; --i) {
                rest = Datum(new PairDatum(std::make_pair(args[i - 1], rest)));
            }
            return rest;
        }

        // Scheme：pair?
        Datum primitive_is_pair(const std::vector<Datum>& args)
        {
            // 恰好一个参数，判断是否为 Pair，返回布尔 Datum
            check_count(args, 1, "pair?");
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_Pair));
        }

        // Scheme：null?
        Datum primitive_is_null(const std::vector<Datum>& args)
        {
            //恰好一个参数，判断是否为 NIL，返回布尔 Datum
            check_count(args, 1, "null?");
            return Datum(std::make_shared<BooleanDatum>(args[0].getType() == Datum_Type::D_NIL));
        }

        // Scheme：list?
        Datum primitive_is_list(const std::vector<Datum>& args)
        {
            // 恰好一个参数，沿 cdr 判断是否以 NIL 结束；NIL 本身也是列表。
            check_count(args, 1, "list?");
            Datum value = args[0];
            while (value.getType() == Datum_Type::D_Pair)
                value = std::static_pointer_cast<PairDatum>(value.base)->value.second;
            return boolean(value.getType() == Datum_Type::D_NIL);
        }

        // Scheme：not
        Datum primitive_not(const std::vector<Datum>& args)
        {
            check_count(args, 1, "not");
            const bool is_false = args[0].getType() == Datum_Type::D_Boolean && !std::static_pointer_cast<BooleanDatum>(args[0].base)->value;
            return boolean(is_false);
        }

        // Scheme：boolean?
        Datum primitive_is_boolean(const std::vector<Datum>& args)
        {
            check_count(args, 1, "boolean?");
            return boolean(args[0].getType() == Datum_Type::D_Boolean);
        }

        // Scheme：number?
        Datum primitive_is_number(const std::vector<Datum>& args)
        {
            check_count(args, 1, "number?");
            const Datum_Type type = args[0].getType();
            return boolean(type == Datum_Type::D_Integer || type == Datum_Type::D_Rational);
        }

        // Scheme：symbol?
        Datum primitive_is_symbol(const std::vector<Datum>& args)
        {
            check_count(args, 1, "symbol?");
            return boolean(args[0].getType() == Datum_Type::D_Symbol);
        }

        // Scheme：eq?
        Datum primitive_eq(const std::vector<Datum>& args)
        {
            check_count(args, 2, "eq?");
            const Datum& a = args[0];
            const Datum& b = args[1];
            if (a.getType() != b.getType()) return boolean(false);
            switch (a.getType()) {
                case Datum_Type::D_Integer:
                    return boolean(std::static_pointer_cast<IntegerDatum>(a.base)->value ==
                                   std::static_pointer_cast<IntegerDatum>(b.base)->value);
                case Datum_Type::D_Boolean:
                    return boolean(std::static_pointer_cast<BooleanDatum>(a.base)->value ==
                                   std::static_pointer_cast<BooleanDatum>(b.base)->value);
                case Datum_Type::D_Symbol:
                    return boolean(std::static_pointer_cast<SymbolDatum>(a.base)->value ==
                                   std::static_pointer_cast<SymbolDatum>(b.base)->value);
                default:
                    return boolean(a.base == b.base);
            }
        }

        // Scheme：equal?
        Datum primitive_equal(const std::vector<Datum>& args)
        {
            check_count(args, 2, "equal?");
            const auto equal = [&](const auto& recursive_equal, const Datum& a, const Datum& b) -> bool {
                const bool a_number = a.getType() == Datum_Type::D_Integer ||
                                      a.getType() == Datum_Type::D_Rational;
                const bool b_number = 
                b.getType() == Datum_Type::D_Integer ||
                                      b.getType() == Datum_Type::D_Rational;
                if (a_number && b_number) {
                    const Fraction x = number(a);
                    const Fraction y = number(b);
                    return x.n * y.d == y.n * x.d;
                }
                if (a.getType() != b.getType()) return false;
                switch (a.getType()) {
                    case Datum_Type::D_Boolean:
                        return std::static_pointer_cast<BooleanDatum>(a.base)->value ==
                               std::static_pointer_cast<BooleanDatum>(b.base)->value;
                    case Datum_Type::D_Character:
                        return std::static_pointer_cast<CharacterDatum>(a.base)->value ==
                               std::static_pointer_cast<CharacterDatum>(b.base)->value;
                    case Datum_Type::D_String:
                        return std::static_pointer_cast<StringDatum>(a.base)->value ==
                               std::static_pointer_cast<StringDatum>(b.base)->value;
                    case Datum_Type::D_Symbol:
                        return std::static_pointer_cast<SymbolDatum>(a.base)->value ==
                               std::static_pointer_cast<SymbolDatum>(b.base)->value;
                    case Datum_Type::D_NIL:
                        return true;
                    case Datum_Type::D_Pair: {
                        const auto x = std::static_pointer_cast<PairDatum>(a.base)->value;
                        const auto y = std::static_pointer_cast<PairDatum>(b.base)->value;
                        //继续用equal递归处理x和y是否相等
                        return recursive_equal(recursive_equal, x.first, y.first) && recursive_equal(recursive_equal, x.second, y.second);
                    }
                    default:
                        return a.base == b.base;
                }
            };
            return boolean(equal(equal, args[0], args[1]));
        }

        // Scheme：write
        Datum primitive_write(const std::vector<Datum>& args)
        {
            check_count(args, 1, "write");
            args[0].base->write(std::cout);
            return Datum(new VoidDatum());
        }

        // Scheme：newline
        Datum primitive_newline(const std::vector<Datum>& args)
        {
            check_count(args, 0, "newline");
            std::cout << '\n';
            return Datum(new VoidDatum());
        }
    }

    EvalResult::EvalResult(Datum value) : result(std::move(value)) {}
    EvalResult::EvalResult(TailCall call) : result(std::move(call)) {}
    EvalResult EvalResult::tail_call(Datum procedure, std::vector<Datum> arguments,
                                     std::shared_ptr<Env> environment)
    {
        return TailCall{std::move(procedure), std::move(arguments), std::move(environment)};
    }

    ProcedureDatum::ProcedureDatum(Datum_Type type) : DatumBase(type) {}
    void ProcedureDatum::write(std::ostream& output) const { output << "#<procedure>"; }

    PrimitiveProcedure::PrimitiveProcedure(
        std::string name, std::function<Datum(const std::vector<Datum>&)> function)
        : ProcedureDatum(Datum_Type::D_Primitive), name(std::move(name)),
          function(std::move(function)) {}
    EvalResult PrimitiveProcedure::apply(const std::vector<Datum>& body, Env& env) const
    {
        // TODO Evaluation: validate arguments and invoke the primitive.
        //直接交给待调用函数本身检查参数
       return EvalResult(function(body));
    }

    ClosureProcedure::ClosureProcedure(std::vector<std::string> parameters,
                                       std::optional<std::string> rest_parameter,
                                       std::vector<ASTNode> body,
                                       std::shared_ptr<Env> captured_environment)
        : ProcedureDatum(Datum_Type::D_Closure), parameters(std::move(parameters)),
          rest_parameter(std::move(rest_parameter)), body(std::move(body)),
          captured_environment(std::move(captured_environment)) {}
    EvalResult ClosureProcedure::apply(const std::vector<Datum>& arguments, Env& env) const
    {
        // TODO Evaluation: bind arguments in the captured lexical environment.
        const size_t n = parameters.size();

        // 固定参数必须够用；没有 rest 参数时，不能多传
        if (arguments.size() < n || (!rest_parameter && arguments.size() != n)) {
        throw std::runtime_error("过程调用的参数数量不正确");
        }
        auto local = std::make_shared<Frame::Env>(captured_environment);
        for (size_t i = 0; i < n; ++i)
            local->add(arguments[i]);
        if (rest_parameter) {
            Datum rest = NilAccessor::nil_datum();
            // 倒着构造 Pair 链
            for (size_t i = arguments.size(); i > n; --i) {
                rest = Datum(new PairDatum(std::make_pair(arguments[i - 1], rest)));
            }
            // 剩余参数整体占一个槽位；没有多余实参时绑定为空表
            local->add(rest);
        }
        Datum value(new VoidDatum());

        // 顺序执行过程体，保留最后一个表达式的结果
        for (const auto& expr : body) {
            auto result = expr->eval(*local, false);
            auto* datum = std::get_if<Datum>(&result.result);
            value = *datum;
        }
        return EvalResult(value);
    }

    Datum evaluate(const ASTNodeBase& node, Env& env, bool tail_position)
    {
        // TODO Evaluation: evaluate an AST, including tail calls if implemented.
        EvalResult result = node.eval(env, tail_position);
        if (auto* value = std::get_if<Datum>(&result.result)) return *value;
        throw SchemeException::Evaluator_Error("基础版本不支持尾调用结果");
    }

    Datum apply(const Datum& proc, const std::vector<Datum>& args, Env& env)
    {
        // TODO Evaluation: validate and invoke a procedure.
        if (proc.getType() != Datum_Type::D_Primitive &&
        proc.getType() != Datum_Type::D_Closure) {
            throw std::runtime_error("调用目标不是函数");
        }
        auto f = std::static_pointer_cast<Evaluator::ProcedureDatum>(proc.base);
        auto result = f->apply(args,env);
        if (auto* value = std::get_if<Datum>(&result.result))
            return *value;
        throw SchemeException::Evaluator_Error("基础版本不支持尾调用结果");
    }

    std::shared_ptr<Env> make_global_environment(CompileEnv& env)
    {
        auto global = std::make_shared<Env>();
        const auto add = [&](const std::string& name,
                             std::function<Datum(const std::vector<Datum>&)> function) {
            env.add(name);
            global->add(Datum(new PrimitiveProcedure(name, std::move(function))));
        };
        add("+", primitive_add);
        add("-", primitive_subtract);
        add("*", primitive_multiply);
        add("/", primitive_divide);
        add("=", primitive_num_equal);
        add("<", primitive_less);
        add(">", primitive_greater);
        add("<=", primitive_less_equal);
        add(">=", primitive_greater_equal);
        add("cons", primitive_cons);
        add("car", primitive_car);
        add("cdr", primitive_cdr);
        add("list", primitive_list);
        add("pair?", primitive_is_pair);
        add("null?", primitive_is_null);
        add("list?", primitive_is_list);
        add("not", primitive_not);
        add("boolean?", primitive_is_boolean);
        add("number?", primitive_is_number);
        add("symbol?", primitive_is_symbol);
        add("eq?", primitive_eq);
        add("equal?", primitive_equal);
        add("write", primitive_write);
        add("newline", primitive_newline);
        return global;
    }
}
