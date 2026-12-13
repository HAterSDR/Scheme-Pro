#ifndef SCHEME_PRO_ANALYZER_H
#define SCHEME_PRO_ANALYZER_H

#include "Datum.h"
#include "Evaluator.h"
#include "Frame.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace AST {
    class ASTNodeBase {
    public:
        virtual ~ASTNodeBase() = default;
        virtual Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const = 0;
    };

    class ASTNode {
    public:
        std::shared_ptr<ASTNodeBase> root;
        ASTNode(ASTNodeBase*);
        explicit ASTNode(std::shared_ptr<ASTNodeBase>);
        ASTNodeBase* operator->() const;
        ASTNodeBase& operator*() const;
        [[nodiscard]] ASTNodeBase* get() const;
    };
    // 常量和 quote 共用这个节点；quote 的参数不再递归分析。
    class LiteralNode : public ASTNodeBase {
        Datum_Utility::Datum value;

    public:
        explicit LiteralNode(Datum_Utility::Datum value);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    // 变量保存解析后的层数和槽位，不保存编译环境指针。
    class VariableNode : public ASTNodeBase {
        int depth, index;

    public:
        VariableNode(int depth, int index);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    class IfNode : public ASTNodeBase {
        ASTNode test, yes;
        std::optional<ASTNode> no;

    public:
        IfNode(ASTNode test, ASTNode yes, std::optional<ASTNode> no = std::nullopt);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    class BeginNode : public ASTNodeBase {
        std::vector<ASTNode> body;

    public:
        explicit BeginNode(std::vector<ASTNode> body);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    // define 的目标是全局槽位，value 是尚未求值的右侧表达式。
    class DefineNode : public ASTNodeBase {
        int index;
        ASTNode value;

    public:
        DefineNode(int index, ASTNode value);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    class SetNode : public ASTNodeBase {
        int depth, index;
        ASTNode value;

    public:
        SetNode(int depth, int index, ASTNode value);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    class LambdaNode : public ASTNodeBase {
        std::vector<std::string> parameters;          // 固定参数
        std::optional<std::string> rest_parameter;   // 接收额外实参
        std::vector<ASTNode> body;

    public:
        LambdaNode(std::vector<std::string> parameters,
                   std::optional<std::string> rest_parameter,
                   std::vector<ASTNode> body);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };

    class CallNode : public ASTNodeBase {
        ASTNode procedure;
        std::vector<ASTNode> args;

    public:
        CallNode(ASTNode procedure, std::vector<ASTNode> args);
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };
}

namespace Analyzer {
    AST::ASTNode analyze(const Datum_Utility::Datum&, Frame::CompileEnv&);
    
}

#endif
