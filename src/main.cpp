#include <iostream>
#include <cstdio>
#include <cctype>
#include "Reader.h"
#include "Analyzer.h"
#include "Frame.h"
#include "Evaluator.h"
#include "Expander.h"

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {
    bool is_interactive_stdin()
    {
#ifdef _WIN32
        return _isatty(_fileno(stdin)) != 0;
#else
        return isatty(fileno(stdin)) != 0;
#endif
    }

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
// 选择bonus C，已向助教反馈问题
int main()
{
    const bool interactive = is_interactive_stdin();
    Reader::CharStream reader(std::cin);
    Frame::CompileEnv compile_env;
    Expander::Expander expander;
    auto running_env = Evaluator::make_global_environment(compile_env);

    while (true) {
        if (interactive)
            std::cout << "scheme> " << std::flush;

        if (reader.peek() == -1 || !has_next_datum(reader))
            break;

        try {
            auto data = Reader::read_datum(reader);
            auto expanded = expander.expand_top_level(data);
            if (!expanded) {
                continue;
            }
            expander.register_aliases(compile_env);
            auto node = Analyzer::analyze(*expanded, compile_env);
            auto value = Evaluator::evaluate(*node, *running_env, true);
            if (value.getType() != Datum_Utility::Datum_Type::D_Void) {
                value.base->write(std::cout);
                std::cout << '\n';
            }
        } catch (const std::exception& e) {
            std::cerr << "错误：" << e.what() << '\n';
        }
    }

    return 0;
}
