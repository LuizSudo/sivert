#include "formatter.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

#include "../../src/parser/parser.hpp"

namespace sivert::formatter {

CodeFormatter::CodeFormatter(const FormattingOptions& options)
    : options_(options) {}

void CodeFormatter::set_options(const FormattingOptions& options) {
  options_ = options;
}

const FormattingOptions& CodeFormatter::get_options() const { return options_; }

bool CodeFormatter::validate_syntax(const std::string& source_code) {
  try {
    Lexer lexer(source_code, "<formatter>");
    Parser parser(lexer.tokenize());
    parser.parse();
    return !parser.has_errors();
  } catch (...) {
    return false;
  }
}

FormattedOutput CodeFormatter::format_code(const std::string& source_code) {
  FormattedOutput output;
  if (!validate_syntax(source_code)) {
    output.success = false;
    output.errors.emplace_back("Syntax errors found in source code");
    return output;
  }

  // Keep formatting conservative until the AST formatter is aligned with the
  // current AST: preserve source text and normalize only trailing whitespace.
  output.content = remove_trailing_whitespace(source_code);
  if (options_.ensure_newline_at_eof && !output.content.empty() &&
      output.content.back() != '\n') {
    output.content.push_back('\n');
  }
  output.stats.lines_formatted = count_lines(output.content);
  output.stats.lines_changed =
      calculate_changed_lines(source_code, output.content);
  return output;
}

FormattedOutput CodeFormatter::format_file(const std::string& file_path) {
  std::ifstream input(file_path, std::ios::binary);
  if (!input) {
    FormattedOutput output;
    output.success = false;
    output.errors.emplace_back("Cannot open file: " + file_path);
    return output;
  }
  std::ostringstream contents;
  contents << input.rdbuf();
  return format_code(contents.str());
}

std::string CodeFormatter::remove_trailing_whitespace(const std::string& text) {
  std::istringstream input(text);
  std::ostringstream output;
  std::string line;
  bool first = true;
  while (std::getline(input, line)) {
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t' ||
                             line.back() == '\r')) {
      line.pop_back();
    }
    if (!first) output << '\n';
    output << line;
    first = false;
  }
  if (!text.empty() && text.back() == '\n') output << '\n';
  return output.str();
}

int CodeFormatter::count_lines(const std::string& text) {
  if (text.empty()) return 0;
  int count = 1;
  for (char c : text) if (c == '\n') ++count;
  if (text.back() == '\n') --count;
  return count;
}

int CodeFormatter::calculate_changed_lines(const std::string& original,
                                           const std::string& formatted) {
  return original == formatted ? 0 : 1;
}

FormattedOutput CodeFormatter::format_range(const std::string& source_code,
                                            int, int) {
  return format_code(source_code);
}

bool CodeFormatter::load_config(const std::string&) { return false; }
void CodeFormatter::save_config(const std::string&) const {}
std::vector<std::string> CodeFormatter::check_style_violations(
    const std::string&) { return {}; }

int FormatterCLI::run(int argc, char* argv[]) {
  const auto options = parse_arguments(argc, argv);
  if (options.input_files.empty()) {
    print_help();
    return argc > 1 ? 2 : 0;
  }
  CodeFormatter formatter;
  bool success = true;
  for (const auto& path : options.input_files) {
    auto result = formatter.format_file(path);
    if (!result.success) {
      success = false;
      for (const auto& error : result.errors)
        std::cerr << path << ": " << error << '\n';
      continue;
    }
    if (options.check_only) {
      if (result.stats.lines_changed != 0) success = false;
    } else if (options.in_place) {
      std::ofstream output(path, std::ios::binary | std::ios::trunc);
      if (!output) { success = false; continue; }
      output << result.content;
    } else {
      std::cout << result.content;
    }
  }
  return success ? 0 : 1;
}

FormatterCLI::CLIOptions FormatterCLI::parse_arguments(int argc, char* argv[]) {
  CLIOptions options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") { print_help(); return {}; }
    if (arg == "--version") { print_version(); return {}; }
    if (arg == "--check") options.check_only = true;
    else if (arg == "--write" || arg == "-i") options.in_place = true;
    else if (!arg.empty() && arg[0] == '-') {
      std::cerr << "Unknown option: " << arg << '\n';
    } else options.input_files.push_back(arg);
  }
  return options;
}

void FormatterCLI::print_help() {
  std::cout << "Usage: sivfmt [--check | --write] <file>...\n";
}
void FormatterCLI::print_version() { std::cout << "sivfmt 1.0.0\n"; }

}  // namespace sivert::formatter
