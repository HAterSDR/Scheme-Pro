#include "Reader.h"
#include "Exception.h"

#include <cctype>
#include <climits>
#include <stdexcept>
#include <numeric>
#include <cstdlib>

namespace Lexer {
    

    bool validSymbol(const std::string& symbol)
    {
        // +、- 是单字符特殊标识符；... 是宏语法保留的特殊标识符。
        if (symbol == "...") return true;
        if (symbol.empty()) return false;
        if (symbol.size() == 1 && CharSets::is_peculiar_identifier(symbol[0]))
            return true;

        if (!CharSets::is_initial(symbol[0])) return false;
        for (size_t i = 1; i < symbol.size(); ++i)
            if (!CharSets::is_initial(symbol[i]) &&
                !CharSets::is_digit(symbol[i]) &&
                !CharSets::is_special_subsequent(symbol[i]))
                return false;
        return true;
    }

    bool CharSets::is_digit(char c)
    {
        return c >= '0' && c <= '9';
    }

    bool CharSets::is_hex_digit(char c)
    {
        return is_digit(c) || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
    }

    bool CharSets::is_initial(char c)
    {
        // 首字符允许 ASCII 字母和 Scheme 规定的特殊起始标点。
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               c == '!' || c == '$' || c == '%' || c == '&' || c == '*' ||
               c == '/' || c == ':' || c == '<' || c == '=' || c == '>' ||
               c == '?' || c == '^' || c == '_' || c == '~';
    }

    bool CharSets::is_special_subsequent(char c)
    {
        // + - . @ 只能追加在普通标识符后面，不能单独作为首字符。
        return c == '+' || c == '-' || c == '.' || c == '@';
    }

    bool CharSets::is_peculiar_identifier(char c)
    {
        return c == '+' || c == '-';
    }

    bool CharSets::is_delimiter(char c)
    {
        // token 可由空白、括号、字符串引号或注释起始符结束。
        return std::isspace(static_cast<unsigned char>(c)) || c == ';' || c == '(' || c == ')' || c == '"'|| c == '\'';
    }

    bool digit_check(size_t radix, char c)
    {
        // TODO Reader: How should a digit be checked against the selected radix?
        switch(radix){
            case 2:{
                if(c >= '0' && c <= '1') return true;
                return false;
            }
            case 8:{
                if(c >= '0' && c <= '7') return true;
                return false;
            }
            case 10:{
                if(CharSets::is_digit(c)) return true;
                return false;
            }
            case 16:{
                if(CharSets::is_hex_digit(c)) return true;
                return false;
            }
            default: break;
        }
        return false;  
    } 

    std::optional<std::variant<int, std::pair<int, int>>>
    validNumber(const std::string& num)
    {
        if (num.empty() || num == "#t" || num == "#f") return std::nullopt;
        //抛出错误的函数
        auto error = [&]() -> void {
            throw SchemeException::Reader_Error("Invalid number: " + num);
        };
        //判断数字是否超出int范围
        auto parse = [&](const std::string& text, int base, bool allow_sign) -> int {
            if (text.empty()) error();
            //判断first位置
            const size_t first = allow_sign && ((text[0] == '+' || text[0] == '-') ? 1 : 0);
            if (first == text.size()) error();
            for (size_t i = first; i < text.size(); ++i){
                //不符合当前base则error
                if (!digit_check(base, text[i])) error();
            }
            size_t used = 0;
            long long value;
            try {
                //用stoll转换进制
                value = std::stoll(text, &used, base);
            } catch (const std::exception&) {
                error();
            }
            if (used != text.size() || value < INT_MIN || value > INT_MAX) error();
            return static_cast<int>(value);
        };

        int base = 10;
        size_t start = 0;
        if (num[0] == '#') {
            if (num.size() < 2) return std::nullopt;
            switch (num[1]) {
                case 'b': base = 2; break;
                case 'o': base = 8; break;
                case 'd': base = 10; break;
                case 'x': base = 16; break;
                default: return std::nullopt;
            }
            start = 2;
            if (start == num.size()) error();
        }
        // 已识别 radix 前缀，或者以十进制数字/带符号数字开头。
        const bool is_number =
        start != 0 ||
        CharSets::is_digit(num[0]) ||
        ((num[0] == '+' || num[0] == '-') &&
        num.size() > 1 &&
        CharSets::is_digit(num[1]));

        if (!is_number)
            return std::nullopt; // +、-、foo/bar 等继续交给符号检查

        const size_t slash = num.find('/', start);

        if (slash != std::string::npos) {
            // 跳过 radix 前缀；分子允许符号，分母不允许
            const int numerator =
                parse(num.substr(start, slash - start), base, true);

            const int denominator =
                parse(num.substr(slash + 1), base, false);

            if (denominator == 0)
                error();
            long long n = numerator;
            long long d = denominator;
            long long g = std::gcd(std::llabs(n), d);
            n /= g;
            d /= g;
            if (d == 1)
                return static_cast<int>(n);
            return std::pair<int, int>{static_cast<int>(n),static_cast<int>(d)};
        }

        // 所有进制的整数都允许一个前导符号
        return parse(num.substr(start), base, true);
    }
}

namespace Reader {
    void skip_space(CharStream&);
    std::string read_token(CharStream&, std::string token = {});
    CharStream::CharStream(std::istream& input) : in_(input) {}

    int CharStream::peek() const
    {
        return in_.peek();
    }

    int CharStream::get()
    {
        const int character = in_.get();
        if (character == '\n') ++line_;
        return character;
    }

    Datum read_datum(CharStream& stream)
    {
        // 每次读取前先跳过空白和整行注释。
        skip_space(stream);
        const int first = stream.peek();
        if (first == -1) throw SchemeException::Reader_Error("输入意外中断");

        // 复合语法按开头字符分流
        if (first == '"'){
            stream.get();
            std::string token;
            
            while(true){
                int c = stream.get();
                if(c == -1){
                    throw SchemeException::Reader_Error("子串未闭合");
                }
                if(c =='"') break;
                if(c == '\\'){
                    c = stream.get();
                    switch(c){
                        case 'n': c = '\n';break;
                        case 't': c = '\t';break;
                        case '\\': c = '\\';break;
                        case '\"': c = '\"';break;
                        case -1: throw SchemeException::Reader_Error("转义后无字符");
                        default : throw SchemeException::Reader_Error("转义非法字符");
                    }
                }
                token.push_back(static_cast<char>(c));
            }
            return Datum(new StringDatum(token));
        }
        if (first == '('){
            stream.get();
            std::vector<Datum> items;
            Datum tail = NilAccessor::nil_datum();
            while(true){
                skip_space(stream);
                if(stream.peek() == -1){
                    throw SchemeException::Reader_Error("列表缺少右括号");
                }
                if(stream.peek() == ')'){
                    stream.get();
                    break;
                }
                if (stream.peek() == '.') {
                // 必须读完整 token，区分独立的 . 和合法符号 ... 。
                std::string token = read_token(stream);

                if (token != ".") {
                    if (!Lexer::validSymbol(token))
                        throw SchemeException::Reader_Error("非法符号: " + token);
                    items.push_back(Datum(new SymbolDatum(token)));
                    continue;
                }

                if (items.empty())
                    throw SchemeException::Reader_Error("点号前必须有元素");

                tail = read_datum(stream); // 点号后恰好读取一个尾部 datum。
                skip_space(stream);

                if (stream.peek() != ')')
                    throw SchemeException::Reader_Error("点号后只能有一个 datum");

                stream.get();
                break;
                }
                items.push_back(read_datum(stream));
            }
            for (auto it = items.rbegin(); it != items.rend(); ++it)
                tail = Datum(new PairDatum(std::make_pair(*it, tail)));
            return tail;
        }
            
        if (first == ')'){
            stream.get();
            throw SchemeException::Reader_Error("意料外的闭合括号");
        }
        
        if (first == '\'' || first == '`' || first == ','){
            stream.get();

            std::string name;
            if (first == '\'') {
                name = "quote";
            } else if (first == '`') {
                name = "quasiquote";
            } else {
                name = "unquote";
                if (stream.peek() == '@') {
                    stream.get();
                    name = "unquote-splicing";
                }
            }

            Datum value = read_datum(stream);
            Datum args(new PairDatum(std::make_pair(value, NilAccessor::nil_datum())));

            return Datum(new PairDatum(std::make_pair(Datum(new SymbolDatum(name)), args)));
        }
            
        // 其余形式只读取一次完整 token，再依次判断数字、布尔值或符号。
        std::string token;

        if (first == '#') {
            stream.get();
            token = "#";

            if (stream.peek() == '\\') {
                stream.get();
                int c = stream.get(); // 此处直接读一个字符，允许它本身是分隔符。

                if (c == -1 || c > 127) throw SchemeException::Reader_Error("缺少合法的 ASCII 字符");

                // 拒绝 #\space之类的多字符写法。
                if (stream.peek() != -1 &&
                    !Lexer::CharSets::is_delimiter(static_cast<char>(stream.peek()))) {
                    throw SchemeException::Reader_Error("字符字面量必须只有一个字符");
                }

                return Datum(new CharacterDatum(static_cast<char>(c)));
            }
        }

        // 若已有 #，把它保存在 token 中；
        token = read_token(stream, token);

        if (token.empty()) throw SchemeException::Reader_Error("Unexpected token");
        const auto number = Lexer::validNumber(token);
        if (number) {
            if (const auto* integer = std::get_if<int>(&*number))
                return Datum(new IntegerDatum(*integer));
            return Datum(new RationalNumberDatum(std::get<std::pair<int, int>>(*number)));
        }
        if (token == "#t") return Datum(new BooleanDatum(true));
        if (token == "#f") return Datum(new BooleanDatum(false));
        if (Lexer::validSymbol(token)) return Datum(new SymbolDatum(token));
        throw SchemeException::Reader_Error("Invalid token: " + token);
    }

    void skip_space(CharStream& stream){
        while (stream.peek() != -1) {
            if (std::isspace(static_cast<unsigned char>(stream.peek()))) {
                stream.get();
            } else if (stream.peek() == ';') {
                while (stream.peek() != -1 && stream.peek() != '\n')
                    stream.get();
            } else {
                break;
            }
        }
    }

    std::string read_token(CharStream& stream, std::string token){
        while (stream.peek() != -1 &&
            !Lexer::CharSets::is_delimiter(static_cast<char>(stream.peek()))) {
            token.push_back(static_cast<char>(stream.get()));
        }
        return token;
    }
}
