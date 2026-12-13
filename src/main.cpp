#include <iostream>
#include "Reader.h"
#include "Analyzer.h"
#include "Frame.h"
#include "Evaluator.h"

namespace {
    // 跳过空白、注释，判断是否还有 datum。
    bool has_next_datum(Reader::CharStream& reader)
    {
        while (reader.peek() != -1) {
            const int c = reader.peek();

            if (std::isspace(static_cast<unsigned char>(c))) {
                reader.get();
            } else if (c == ';') {
                while (reader.peek() != -1 && reader.get() != '\n') {}
            } else {
                return true;
            }
        }
        return false;
    }
}

int main()
{
    // TODO main interactive loop: connect Reader, Analyzer and Evaluation.
    // After Subtask 5, expand each datum before analysis.
    Reader::CharStream reader(std::cin);
    Frame::CompileEnv compile_env = Frame::CompileEnv();
    auto running_env = Evaluator::make_global_environment(compile_env);
    try{
        while(has_next_datum(reader)){
            auto data = Reader::read_datum(reader);
            try{
                auto node =  Analyzer::analyze(data, compile_env);
                auto value = Evaluator::evaluate(*node.get(), *running_env, true);
                if (value.getType() != Datum_Utility::Datum_Type::D_Void) {
                    value.base->write(std::cout);
                    std::cout << '\n';
                }
            }
            catch(const std::exception& e){
                std::cerr << "错误：" << e.what() << '\n';
            }
            
        }
    }
    catch(const std::exception& e){
        std::cerr << "读取错误：" << e.what() << '\n';
        return 1;
    }
    
    return 0;
}
