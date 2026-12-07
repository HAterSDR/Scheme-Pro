#include "Analyzer.h"
#include "Exception.h"

#include <utility>

namespace AST {
    ASTNode::ASTNode(ASTNodeBase* value) : root(value) {}
    ASTNode::ASTNode(std::shared_ptr<ASTNodeBase> value) : root(std::move(value)) {}
    ASTNodeBase* ASTNode::operator->() const { return root.get(); }
    ASTNodeBase& ASTNode::operator*() const { return *root; }
    ASTNodeBase* ASTNode::get() const { return root.get(); }
    
}

namespace Analyzer {
    AST::ASTNode analyze(const Datum_Utility::Datum& exp, Frame::CompileEnv& env)
    {
        // TODO Analyzer: design the AST and analyze the core language.
        auto type = exp.getType();
        switch(type){
            case Datum_Utility::Datum_Type::D_Boolean:
            case Datum_Utility::Datum_Type::D_Character:
            case Datum_Utility::Datum_Type::D_Integer:
            case Datum_Utility::Datum_Type::D_Rational:
            case Datum_Utility::Datum_Type::D_String:{
                
            }
        }
    }
}
