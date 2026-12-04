#include "Reader.h"
#include "Exception.h"

#include <stdexcept>

namespace Lexer {
    bool validSymbol(const std::string& symbol)
    {
        // TODO Reader: Which ordinary and peculiar identifiers are valid?
        
    }

    bool CharSets::is_digit(char c)
    {
        // TODO Reader: Which characters are ASCII decimal digits?
        if(c >= '0' && c <= '9') return true;
        return false;
    }

    bool CharSets::is_hex_digit(char c)
    {
        // TODO Reader: Which characters are hexadecimal digits?
        if(is_digit(c)) return true;
        if(c  >= 'A' && c <= 'F') return true;
        if(c  >= 'a' && c <= 'f') return true;
        return false;
    }

    bool CharSets::is_initial(char c)
    {
        // TODO Reader: Which characters may begin an identifier?
        if(c >= 'A' && c <= 'Z') return true;
        if(c >= 'a' && c <= 'z') return true;
        
    }

    bool CharSets::is_special_subsequent(char c)
    {
        // TODO Reader: Which punctuation may follow an identifier's first character?
        if(c == '+') return true;
        if(c == '-') return true;
        if(c == '.') return true;
        if(c == '@') return true;
    }

    bool CharSets::is_peculiar_identifier(char c)
    {
        // TODO Reader: Which single special characters are identifiers?
        if(c == '+'|| c == '-') return true;
        return false;
    }

    bool CharSets::is_delimiter(char c)
    {
        // TODO Reader: Which whitespace and punctuation characters delimit tokens?
        if(c == ' ') return true;
        if(c == ';') return true;
        if(c == '(') return true;
        if(c == ')') return true;
        return false;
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
            defalut: break;
        }
        return false;  
    } 

    std::optional<std::variant<int, std::pair<int, int>>>
    validNumber(const std::string& num)
    {
        // TODO Reader: How should integers and exact rational numbers be distinguished?
        bool IsNegative = false;
        if(validSymbol(num)) return std::nullopt;

        if(num.find('/') != std::string::npos){
            size_t pos = num.find('/');
            std::string n = num.substr(0, pos);
            std::string d = num.substr(pos + 1);
            if(d == ""){
                //报错
            }
            if(n == ""){
                //返回nullopt
            }
            if(n[0] == '+'){
                IsNegative = false;
                n.erase(0,1);
            }
            if(n[0] == '-'){
                IsNegative = true;
                n.erase(0,1);
            }
            if(d == "0" || d[0] == '-' || d[0] == '+'){
                //报错
            }
            for(int i = 0;i < n.length();i++){
                if(!digit_check(10, n[i])){
                    //报错
                }
            }
            if(n > "2147483647" || d > "2147483647"){
                //报错
            }
            //组装
        }
        if(num.length() > 2){
            if(num[0] == '#'){
                size_t radix;
                switch(num[1]){
                    case 'b':{
                        radix = 2;
                        break;
                    }
                    case 'o':{
                        radix = 8;
                        break;
                    }
                    case 'd':{
                        radix = 10;
                        break;
                    }
                    case 'x':{
                        radix = 16;
                        break;
                    }
                    default: return std::nullopt;
                }
                std::string real_num = num.substr(2);
                for(int i = 0;i < real_num.length();i++){
                    if(!digit_check(radix, real_num[i])){
                        //报错
                    }
                }
                //转换范围后组装
            }
            //组装
        }
        //普通十进制数
        for(const auto& b : num){
            if(!CharSets::is_digit(b)){
                //报错
            }
        }
        //组装
    }
}

namespace Reader {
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

    Datum read_datum(CharStream&)
    {
        // TODO Reader: How should atoms, lists, comments, and abbreviations be read?
        throw SchemeException::Reader_Error("Reader implementation is incomplete");
    }
}
