// web_io.cpp
// Connects cin/cout to the on-screen terminal in index.html.
// Your game file doesn't need any changes: just compile this alongside it.

#include <emscripten.h>
#include <iostream>
#include <streambuf>

// Send one character to the page's terminal.
EM_JS(void, web_putchar, (int c), {
  Module.putChar(c);
});

// Wait (without freezing the page) until the player types a line, then return it one char at a time.
EM_ASYNC_JS(int, web_getchar, (), {
  return await Module.getChar();
});

class WebOut : public std::streambuf {
protected:
  int_type overflow(int_type c) override {
    if (c != traits_type::eof()) web_putchar(c);
    return c;
  }
};

class WebIn : public std::streambuf {
  char ch;
protected:
  int_type underflow() override {
    ch = static_cast<char>(web_getchar());
    setg(&ch, &ch, &ch + 1);
    return traits_type::to_int_type(ch);
  }
};

static WebOut webOut;
static WebIn webIn;

// Runs before main(): point cin and cout at the browser terminal.
static struct Installer {
  Installer() {
    std::cout.rdbuf(&webOut);
    std::cin.rdbuf(&webIn);
  }
} installer;
