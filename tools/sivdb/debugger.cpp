#include "debugger.hpp"
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>

namespace sivert::debugger {

// GDBDebugger Implementation
GDBDebugger::GDBDebugger(const std::string& gdb_path) : gdb_path_(gdb_path) {}

GDBDebugger::~GDBDebugger() {
  stop_session();
}

bool GDBDebugger::start_session(const std::string& program_path,
                                const std::vector<std::string>& args,
                                const std::string& working_dir) {
  if (state_ != DebuggerState::NOT_STARTED) {
    return false;
  }

  program_path_ = program_path;

  if (!start_gdb_process()) {
    return false;
  }

  // Load the program
  if (!send_command("file " + program_path)) {
    stop_gdb_process();
    return false;
  }

  // Set arguments if provided
  if (!args.empty()) {
    std::string args_str = "set args";
    for (const auto& arg : args) {
      args_str += " " + escape_gdb_string(arg);
    }
    send_command(args_str);
  }

  // Set working directory if provided
  if (!working_dir.empty()) {
    send_command("cd " + working_dir);
  }

  // Configure GDB for better output
  send_command("set confirm off");
  send_command("set pagination off");
  send_command("set print pretty on");
  send_command("set print array on");
  send_command("set print elements 200");

  state_ = DebuggerState::STOPPED;

  // Start output processing threads
  output_thread_ = std::thread(&GDBDebugger::process_gdb_output, this);
  error_thread_ = std::thread(&GDBDebugger::process_gdb_errors, this);

  return true;
}

bool GDBDebugger::continue_execution() {
  if (state_ != DebuggerState::PAUSED && state_ != DebuggerState::STOPPED) {
    return false;
  }

  if (send_command("continue")) {
    state_ = DebuggerState::RUNNING;
    return true;
  }

  return false;
}

bool GDBDebugger::step(StepType type) {
  if (state_ != DebuggerState::PAUSED && state_ != DebuggerState::STOPPED) {
    return false;
  }

  std::string command = step_type_to_command(type);
  if (send_command(command)) {
    state_ = DebuggerState::RUNNING;
    return true;
  }

  return false;
}

int GDBDebugger::set_breakpoint(const SourceLocation& location,
                                const std::string& condition) {
  std::string command =
      "break " + location.file_path + ":" + std::to_string(location.line);

  if (!condition.empty()) {
    command += " if " + condition;
  }

  if (send_command(command)) {
    Breakpoint bp;
    bp.id = next_breakpoint_id_++;
    bp.location = location;
    bp.condition = condition;
    bp.enabled = true;

    breakpoints_[bp.id] = bp;
    return bp.id;
  }

  return -1;
}

bool GDBDebugger::remove_breakpoint(int breakpoint_id) {
  auto it = breakpoints_.find(breakpoint_id);
  if (it == breakpoints_.end()) {
    return false;
  }

  // Find GDB breakpoint number (simplified - in real implementation, track this)
  std::string command = "delete " + std::to_string(breakpoint_id);

  if (send_command(command)) {
    breakpoints_.erase(it);
    return true;
  }

  return false;
}

std::vector<StackFrame> GDBDebugger::get_call_stack() {
  if (!send_command("backtrace")) {
    return {};
  }

  std::string response = read_response();
  return parse_backtrace(response);
}

std::vector<Variable> GDBDebugger::get_local_variables(int frame_id) {
  std::string command = "info locals";
  if (frame_id > 0) {
    command = "frame " + std::to_string(frame_id) + "\ninfo locals";
  }

  if (!send_command(command)) {
    return {};
  }

  std::string response = read_response();
  return parse_variables(response);
}

std::optional<Variable> GDBDebugger::evaluate_expression(
    const std::string& expression, int frame_id) {
  std::string command = "print " + expression;
  if (frame_id > 0) {
    command = "frame " + std::to_string(frame_id) + "\n" + command;
  }

  if (!send_command(command)) {
    return std::nullopt;
  }

  std::string response = read_response();

  // Parse GDB print output
  std::regex print_regex(R"(\$\d+ = (.+))");
  std::smatch matches;

  if (std::regex_search(response, matches, print_regex)) {
    Variable var;
    var.name = expression;
    var.value = matches[1].str();
    var.type = "auto";  // GDB doesn't always provide type info in print
    return var;
  }

  return std::nullopt;
}

// Private helper methods
bool GDBDebugger::start_gdb_process() {
  // Create pipes for communication
  if (pipe(stdin_pipe_) == -1 || pipe(stdout_pipe_) == -1 ||
      pipe(stderr_pipe_) == -1) {
    return false;
  }

  gdb_process_id_ = fork();

  if (gdb_process_id_ == -1) {
    return false;
  } else if (gdb_process_id_ == 0) {
    // Child process - exec GDB
    dup2(stdin_pipe_[0], STDIN_FILENO);
    dup2(stdout_pipe_[1], STDOUT_FILENO);
    dup2(stderr_pipe_[1], STDERR_FILENO);

    // Close unused pipe ends
    close(stdin_pipe_[1]);
    close(stdout_pipe_[0]);
    close(stderr_pipe_[0]);

    execl(gdb_path_.c_str(), gdb_path_.c_str(), "--interpreter=mi", nullptr);
    exit(1);
  } else {
    // Parent process
    close(stdin_pipe_[0]);
    close(stdout_pipe_[1]);
    close(stderr_pipe_[1]);

    return true;
  }
}

bool GDBDebugger::send_command(const std::string& command) {
  std::lock_guard<std::mutex> lock(state_mutex_);

  std::string full_command = command + "\n";
  ssize_t written =
      write(stdin_pipe_[1], full_command.c_str(), full_command.length());

  return written == static_cast<ssize_t>(full_command.length());
}

std::string GDBDebugger::read_response() {
  std::string response;
  char buffer[4096];

  ssize_t bytes_read = read(stdout_pipe_[0], buffer, sizeof(buffer) - 1);
  if (bytes_read > 0) {
    buffer[bytes_read] = '\0';
    response = buffer;
  }

  return response;
}

void GDBDebugger::process_gdb_output() {
  char buffer[4096];

  while (!should_stop_) {
    ssize_t bytes_read = read(stdout_pipe_[0], buffer, sizeof(buffer) - 1);
    if (bytes_read > 0) {
      buffer[bytes_read] = '\0';
      std::string output(buffer);

      // Parse and handle events
      DebugEvent event = parse_gdb_event(output);
      if (event_handler_) {
        event_handler_(event);
      }
    }
  }
}

DebugEvent GDBDebugger::parse_gdb_event(const std::string& output) {
  DebugEvent event;

  // Parse GDB/MI output (simplified)
  if (output.find("*stopped") != std::string::npos) {
    if (output.find("reason=\"breakpoint-hit\"") != std::string::npos) {
      event.type = DebugEvent::Type::BREAKPOINT_HIT;
      state_ = DebuggerState::PAUSED;
    } else if (output.find("reason=\"end-stepping-range\"") !=
               std::string::npos) {
      event.type = DebugEvent::Type::STEP_COMPLETE;
      state_ = DebuggerState::PAUSED;
    }

    // Parse location information
    std::regex location_regex("file=\"([^\"]+)\", line=\"(\\d+)\"");
    std::smatch matches;
    if (std::regex_search(output, matches, location_regex)) {
      current_location_.file_path = matches[1].str();
      current_location_.line = std::stoi(matches[2].str());
      event.location = current_location_;
    }
  } else if (output.find("*running") != std::string::npos) {
    state_ = DebuggerState::RUNNING;
  }

  return event;
}

std::vector<StackFrame> GDBDebugger::parse_backtrace(
    const std::string& output) {
  std::vector<StackFrame> frames;

  std::istringstream stream(output);
  std::string line;

  std::regex frame_regex(R"(#(\d+)\s+(.+)\s+at\s+([^:]+):(\d+))");

  while (std::getline(stream, line)) {
    std::smatch matches;
    if (std::regex_search(line, matches, frame_regex)) {
      StackFrame frame;
      frame.frame_id = std::stoi(matches[1].str());
      frame.function_name = matches[2].str();
      frame.location.file_path = matches[3].str();
      frame.location.line = std::stoi(matches[4].str());

      frames.push_back(frame);
    }
  }

  return frames;
}

std::string GDBDebugger::step_type_to_command(StepType type) {
  switch (type) {
    case StepType::STEP_OVER:
      return "next";
    case StepType::STEP_INTO:
      return "step";
    case StepType::STEP_OUT:
      return "finish";
    case StepType::STEP_INSTRUCTION:
      return "nexti";
    default:
      return "next";
  }
}

bool GDBDebugger::attach_to_process(int pid) {
  (void)pid;
  return false;
}

bool GDBDebugger::stop_session() {
  should_stop_ = true;
  stop_gdb_process();
  state_ = DebuggerState::STOPPED;
  return true;
}

bool GDBDebugger::pause_execution() {
  if (!send_command("interrupt")) {
    return false;
  }
  state_ = DebuggerState::PAUSED;
  return true;
}

bool GDBDebugger::restart() {
  stop_session();
  std::vector<std::string> args;
  return start_session(program_path_, args);
}

bool GDBDebugger::stop_gdb_process() {
  return true;
}

void GDBDebugger::process_gdb_errors() {
  char buffer[4096];
  while (!should_stop_) {
    ssize_t bytes_read = read(stderr_pipe_[0], buffer, sizeof(buffer) - 1);
    if (bytes_read <= 0) {
      break;
    }
  }
}

std::vector<Variable> GDBDebugger::parse_variables(
    const std::string& output) {
  (void)output;
  return {};
}

Variable GDBDebugger::parse_variable(const std::string& line) {
  Variable var;
  var.name = line;
  return var;
}

std::string GDBDebugger::escape_gdb_string(const std::string& str) {
  std::string result;
  result.reserve(str.size() + 2);
  result.push_back('"');
  for (char c : str) {
    if (c == '\\' || c == '"') {
      result.push_back('\\');
    }
    result.push_back(c);
  }
  result.push_back('"');
  return result;
}

bool GDBDebugger::enable_breakpoint(int breakpoint_id, bool enabled) {
  auto it = breakpoints_.find(breakpoint_id);
  if (it == breakpoints_.end()) {
    return false;
  }
  it->second.enabled = enabled;
  return true;
}

std::vector<Breakpoint> GDBDebugger::get_breakpoints() const {
  std::vector<Breakpoint> result;
  result.reserve(breakpoints_.size());
  for (const auto& entry : breakpoints_) {
    result.push_back(entry.second);
  }
  return result;
}

int GDBDebugger::add_watch(const std::string& expression) {
  int id = next_watch_id_++;
  WatchExpression watch;
  watch.id = id;
  watch.expression = expression;
  watches_[id] = watch;
  return id;
}

bool GDBDebugger::remove_watch(int watch_id) {
  return watches_.erase(watch_id) > 0;
}

std::vector<WatchExpression> GDBDebugger::get_watches() {
  std::vector<WatchExpression> result;
  result.reserve(watches_.size());
  for (const auto& entry : watches_) {
    result.push_back(entry.second);
  }
  return result;
}

DebuggerState GDBDebugger::get_state() const {
  return state_;
}

SourceLocation GDBDebugger::get_current_location() const {
  return current_location_;
}

void GDBDebugger::set_event_handler(
    std::function<void(const DebugEvent&)> handler) {
  event_handler_ = std::move(handler);
}

// DebuggerCLI Implementation
DebuggerCLI::DebuggerCLI(std::shared_ptr<IDebugger> debugger)
    : debugger_(debugger) {
  debugger_->set_event_handler(
      [this](const DebugEvent& event) { on_debug_event(event); });
}

int DebuggerCLI::run(int argc, char* argv[]) {
  if (argc < 2) {
    std::cout << "Usage: sivdb <program> [args...]" << std::endl;
    return 1;
  }

  std::string program_path = argv[1];
  std::vector<std::string> args;

  for (int i = 2; i < argc; ++i) {
    args.push_back(argv[i]);
  }

  if (!debugger_->start_session(program_path, args)) {
    std::cerr << "Failed to start debug session" << std::endl;
    return 1;
  }

  std::cout << "Sivert Debugger - debugging " << program_path << std::endl;
  std::cout << "Type 'help' for available commands" << std::endl;

  interactive_mode();

  return 0;
}

void DebuggerCLI::interactive_mode() {
  interactive_ = true;
  std::string input;

  while (interactive_) {
    std::cout << "(sivdb) ";
    std::getline(std::cin, input);

    if (std::cin.eof()) {
      break;
    }

    handle_command(input);
  }
}

void DebuggerCLI::handle_command(const std::string& command) {
  auto tokens = parse_command(command);
  if (tokens.empty()) {
    return;
  }

  execute_command(tokens);
}

void DebuggerCLI::execute_command(const std::vector<std::string>& tokens) {
  const std::string& cmd = tokens[0];

  if (cmd == "help" || cmd == "h") {
    print_help();
  } else if (cmd == "run" || cmd == "r") {
    cmd_run(tokens);
  } else if (cmd == "break" || cmd == "b") {
    cmd_break(tokens);
  } else if (cmd == "continue" || cmd == "c") {
    cmd_continue(tokens);
  } else if (cmd == "step" || cmd == "s") {
    cmd_step(tokens);
  } else if (cmd == "next" || cmd == "n") {
    cmd_next(tokens);
  } else if (cmd == "finish" || cmd == "f") {
    cmd_finish(tokens);
  } else if (cmd == "print" || cmd == "p") {
    cmd_print(tokens);
  } else if (cmd == "watch" || cmd == "w") {
    cmd_watch(tokens);
  } else if (cmd == "backtrace" || cmd == "bt") {
    cmd_backtrace(tokens);
  } else if (cmd == "info" || cmd == "i") {
    cmd_info(tokens);
  } else if (cmd == "list" || cmd == "l") {
    cmd_list(tokens);
  } else if (cmd == "quit" || cmd == "q") {
    cmd_quit(tokens);
  } else {
    std::cout << "Unknown command: " << cmd << std::endl;
    std::cout << "Type 'help' for available commands" << std::endl;
  }
}

void DebuggerCLI::cmd_run(const std::vector<std::string>& args) {
  if (debugger_->continue_execution()) {
    std::cout << "Starting program..." << std::endl;
  } else {
    std::cout << "Failed to start program" << std::endl;
  }
}

void DebuggerCLI::cmd_break(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    std::cout << "Usage: break <file:line> [condition]" << std::endl;
    return;
  }

  std::string location_str = args[1];
  std::string condition = args.size() > 2 ? args[2] : "";

  // Parse location (simplified)
  size_t colon_pos = location_str.find(':');
  if (colon_pos == std::string::npos) {
    std::cout << "Invalid location format. Use file:line" << std::endl;
    return;
  }

  SourceLocation location;
  location.file_path = location_str.substr(0, colon_pos);
  location.line = std::stoi(location_str.substr(colon_pos + 1));

  int bp_id = debugger_->set_breakpoint(location, condition);
  if (bp_id > 0) {
    std::cout << "Breakpoint " << bp_id << " set at " << location.to_string()
              << std::endl;
  } else {
    std::cout << "Failed to set breakpoint" << std::endl;
  }
}

void DebuggerCLI::cmd_continue(const std::vector<std::string>& args) {
  if (debugger_->continue_execution()) {
    std::cout << "Continuing..." << std::endl;
  } else {
    std::cout << "Cannot continue" << std::endl;
  }
}

void DebuggerCLI::cmd_step(const std::vector<std::string>& args) {
  if (debugger_->step(StepType::STEP_INTO)) {
    std::cout << "Stepping into..." << std::endl;
  } else {
    std::cout << "Cannot step" << std::endl;
  }
}

void DebuggerCLI::cmd_print(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    std::cout << "Usage: print <expression>" << std::endl;
    return;
  }

  std::string expression = args[1];
  auto result = debugger_->evaluate_expression(expression);

  if (result) {
    std::cout << expression << " = " << result->value << std::endl;
  } else {
    std::cout << "Cannot evaluate expression: " << expression << std::endl;
  }
}

void DebuggerCLI::cmd_backtrace(const std::vector<std::string>& args) {
  print_call_stack();
}

void DebuggerCLI::print_call_stack() {
  auto frames = debugger_->get_call_stack();

  std::cout << "Call stack:" << std::endl;
  for (const auto& frame : frames) {
    std::cout << format_stack_frame(frame) << std::endl;
  }
}

void DebuggerCLI::print_help() {
  std::cout << R"(
Sivert Debugger Commands:

Execution Control:
  run, r                    Start or restart the program
  continue, c               Continue execution
  step, s                   Step into function calls
  next, n                   Step over function calls
  finish, f                 Step out of current function

Breakpoints:
  break <file:line>, b      Set breakpoint at location
  break <file:line> <cond>  Set conditional breakpoint
  info breakpoints          List all breakpoints

Inspection:
  print <expr>, p           Evaluate and print expression
  watch <expr>, w           Add watch expression
  backtrace, bt             Show call stack
  info locals               Show local variables
  list, l                   Show source code

Navigation:
  info registers            Show CPU registers
  info threads              Show all threads

General:
  help, h                   Show this help
  quit, q                   Exit debugger
)";
}

void DebuggerCLI::on_debug_event(const DebugEvent& event) {
  switch (event.type) {
    case DebugEvent::Type::BREAKPOINT_HIT:
      std::cout << "\nBreakpoint hit at " << event.location.to_string()
                << std::endl;
      print_source_context(event.location);
      break;

    case DebugEvent::Type::STEP_COMPLETE:
      std::cout << "\nStepped to " << event.location.to_string() << std::endl;
      print_source_context(event.location);
      break;

    case DebugEvent::Type::PROGRAM_EXITED:
      std::cout << "\nProgram exited with code " << event.exit_code
                << std::endl;
      break;

    case DebugEvent::Type::ERROR_OCCURRED:
      std::cout << "\nError: " << event.message << std::endl;
      break;

    default:
      break;
  }
}

std::string DebuggerCLI::format_stack_frame(const StackFrame& frame) {
  return "#" + std::to_string(frame.frame_id) + " " + frame.function_name +
         " at " + frame.location.to_string();
}

std::vector<std::string> DebuggerCLI::parse_command(
    const std::string& input) {
  std::istringstream stream(input);
  std::vector<std::string> tokens;
  std::string token;
  while (stream >> token) {
    tokens.push_back(token);
  }
  return tokens;
}

void DebuggerCLI::print_status() {
  auto state = debugger_->get_state();
  std::cout << "Debugger state: ";
  switch (state) {
    case DebuggerState::NOT_STARTED:
      std::cout << "not started";
      break;
    case DebuggerState::RUNNING:
      std::cout << "running";
      break;
    case DebuggerState::PAUSED:
      std::cout << "paused";
      break;
    case DebuggerState::STOPPED:
      std::cout << "stopped";
      break;
    case DebuggerState::ERROR:
      std::cout << "error";
      break;
  }
  std::cout << std::endl;
}

void DebuggerCLI::print_local_variables() {
  auto vars = debugger_->get_local_variables();
  std::cout << "Local variables:" << std::endl;
  for (const auto& var : vars) {
    std::cout << format_variable(var) << std::endl;
  }
}

void DebuggerCLI::print_breakpoints() {
  auto bps = debugger_->get_breakpoints();
  std::cout << "Breakpoints:" << std::endl;
  for (const auto& bp : bps) {
    std::cout << "#" << bp.id << " at " << bp.location.to_string()
              << (bp.enabled ? " [enabled]" : " [disabled]") << std::endl;
  }
}

void DebuggerCLI::print_watches() {
  auto ws = debugger_->get_watches();
  std::cout << "Watches:" << std::endl;
  for (const auto& w : ws) {
    std::cout << "#" << w.id << ": " << w.expression << std::endl;
  }
}

void DebuggerCLI::cmd_next(const std::vector<std::string>& args) {
  (void)args;
  if (debugger_->step(StepType::STEP_OVER)) {
    std::cout << "Stepping over..." << std::endl;
  } else {
    std::cout << "Cannot step over" << std::endl;
  }
}

void DebuggerCLI::cmd_finish(const std::vector<std::string>& args) {
  (void)args;
  if (debugger_->step(StepType::STEP_OUT)) {
    std::cout << "Finishing current function..." << std::endl;
  } else {
    std::cout << "Cannot finish" << std::endl;
  }
}

void DebuggerCLI::cmd_watch(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    std::cout << "Usage: watch <expression>" << std::endl;
    return;
  }
  std::string expression = args[1];
  int id = debugger_->add_watch(expression);
  if (id > 0) {
    std::cout << "Watch " << id << " added for expression '" << expression
              << "'" << std::endl;
  } else {
    std::cout << "Failed to add watch" << std::endl;
  }
}

void DebuggerCLI::cmd_list(const std::vector<std::string>& args) {
  (void)args;
  print_source_context(debugger_->get_current_location());
}

void DebuggerCLI::cmd_info(const std::vector<std::string>& args) {
  if (args.size() < 2) {
    std::cout << "Usage: info <breakpoints|locals|watches|stack>"
              << std::endl;
    return;
  }
  const std::string& what = args[1];
  if (what == "breakpoints") {
    print_breakpoints();
  } else if (what == "locals") {
    print_local_variables();
  } else if (what == "watches") {
    print_watches();
  } else if (what == "stack") {
    print_call_stack();
  } else {
    std::cout << "Unknown info target: " << what << std::endl;
  }
}

void DebuggerCLI::cmd_quit(const std::vector<std::string>& args) {
  (void)args;
  interactive_ = false;
  debugger_->stop_session();
}

void DebuggerCLI::print_source_context(const SourceLocation& location,
                                       int context_lines) {
  (void)context_lines;
  std::cout << location.to_string() << std::endl;
}

std::string DebuggerCLI::format_variable(const Variable& var, int indent) {
  std::string result(indent, ' ');
  result += var.name.empty() ? "<unnamed>" : var.name;
  if (!var.value.empty()) {
    result += " = " + var.value;
  }
  return result;
}

// DebuggerFactory Implementation
std::shared_ptr<IDebugger> DebuggerFactory::create_debugger(DebuggerType type) {
  switch (type) {
    case DebuggerType::GDB:
      return std::make_shared<GDBDebugger>();
    default:
      return nullptr;
  }
}

DebuggerFactory::DebuggerType DebuggerFactory::detect_best_debugger() {
  // Check for available debuggers
  if (system("which gdb > /dev/null 2>&1") == 0) {
    return DebuggerType::GDB;
  }

  return DebuggerType::GDB;  // Default fallback
}

}  // namespace sivert::debugger
