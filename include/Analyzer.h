#ifndef SCHEME_PRO_ANALYZER_H
#define SCHEME_PRO_ANALYZER_H

#include "Datum.h"
#include "Evaluator.h"
#include "Frame.h"

#include <memory>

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
    class LiteralNode:ASTNodeBase{
        Datum_Utility::Datum value;
        public:
            explicit LiteralNode(Datum_Utility::Datum value);
            Evaluator::EvalResult eval(Frame::Env& env, bool tail_position) const override;
    };
    class VariableNode:ASTNodeBase{
        int depth, index;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class IfNode:ASTNodeBase{
        ASTNode test, yes;
        std::optional<ASTNode> no;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class BeginNode:ASTNodeBase{
        std::vector<ASTNode> body;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class DefineNode:ASTNodeBase{
        Frame::CompileEnv index;
        ASTNode value;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class SetNode:ASTNodeBase{
        int depth;
        Frame::CompileEnv index;
        ASTNode value;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class LambdaNode:ASTNodeBase{
        std::string var1;
        std::vector<std::string> aftervar;
        std::vector<ASTNode> body;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
    class CallNode:ASTNodeBase{
        ASTNode procedure;
        std::vector<ASTNode> args;
        Evaluator::EvalResult eval(Frame::Env& env, bool tail_position);
    };
}

namespace Analyzer {
    AST::ASTNode analyze(const Datum_Utility::Datum&, Frame::CompileEnv&);
}

#endif
