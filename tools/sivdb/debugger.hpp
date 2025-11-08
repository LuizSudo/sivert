#pragma once

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

namespace sivert::debugger {

// Debug information structures
struct SourceLocation {
  std::string file_path;
  int line = 0;
  int column = 0;

  std::string to_string() const {
    return file_path + ":" + std::to_string(line) + ":" +
           std::to_string(column);
  }
};

struct Variable {
  std::string name;
  std::string type;
  std::string value;
  std::string address;
  bool is_pointer = false;
  bool is_reference = false;
  std::vector<Variable> members;  // For structs/objects
};

struct StackFrame {
  std::string function_name;
  SourceLocation location;
  std::vector<Variable> local_variables;
  std::vector<Variable> parameters;
  std::string frame_address;
  int frame_id = 0;
};

struct Breakpoint {
  int id = 0;
  SourceLocation location;
  std::string condition;
  int hit_count = 0;
  bool enabled = true;
  bool temporary = false;   // One-time breakpoint
  std::string log_message;  // For logpoints
};

struct WatchExpression {
  int id = 0;
  std::string expression;
  std::string value;
  std::string type;
  bool enabled = true;
};

// Debugger state
enum class DebuggerState { NOT_STARTED, RUNNING, PAUSED, STOPPED, ERROR };

enum class StepType {
  STEP_OVER,        // Step to next line in current function
  STEP_INTO,        // Step into function calls
  STEP_OUT,         // Step out of current function
  STEP_INSTRUCTION  // Step single instruction
};

// Debug events
struct DebugEvent {
  enum class Type {
    BREAKPOINT_HIT,
    STEP_COMPLETE,
    PROGRAM_EXITED,
    EXCEPTION_THROWN,
    OUTPUT_RECEIVED,
    ERROR_OCCURRED
  };

  Type type;
  std::string message;
  SourceLocation location;
  std::vector<StackFrame> call_stack;
  int exit_code = 0;
};

// Debugger interface
class IDebugger {
 public:
  virtual ~IDebugger() = default;

  // Session management
  virtual bool start_session(const std::string& program_path,
                             const std::vector<std::string>& args = {},
                             const std::string& working_dir = "") = 0;
  virtual bool attach_to_process(int pid) = 0;
  virtual bool stop_session() = 0;

  // Execution control
  virtual bool continue_execution() = 0;
  virtual bool pause_execution() = 0;
  virtual bool step(StepType type) = 0;
  virtual bool restart() = 0;

  // Breakpoints
  virtual int set_breakpoint(const SourceLocation& location,
                             const std::string& condition = "") = 0;
  virtual bool remove_breakpoint(int breakpoint_id) = 0;
  virtual bool enable_breakpoint(int breakpoint_id, bool enabled) = 0;
  virtual std::vector<Breakpoint> get_breakpoints() const = 0;

  // Call stack and variables
  virtual std::vector<StackFrame> get_call_stack() = 0;
  virtual std::vector<Variable> get_local_variables(int frame_id = 0) = 0;
  virtual std::optional<Variable> evaluate_expression(
      const std::string& expression, int frame_id = 0) = 0;

  // Watch expressions
  virtual int add_watch(const std::string& expression) = 0;
  virtual bool remove_watch(int watch_id) = 0;
  virtual std::vector<WatchExpression> get_watches() = 0;

  // State
  virtual DebuggerState get_state() const = 0;
  virtual SourceLocation get_current_location() const = 0;

  // Events
  virtual void set_event_handler(
      std::function<void(const DebugEvent&)> handler) = 0;
};

// GDB-based debugger implementation
class GDBDebugger : public IDebugger {
 public:
  explicit GDBDebugger(const std::string& gdb_path = "gdb");
  ~GDBDebugger() override;

  // IDebugger implementation
  bool start_session(const std::string& program_path,
                     const std::vector<std::string>& args = {},
                     const std::string& working_dir = "") override;
  bool attach_to_process(int pid) override;
  bool stop_session() override;

  bool continue_execution() override;
  bool pause_execution() override;
  bool step(StepType type) override;
  bool restart() override;

  int set_breakpoint(const SourceLocation& location,
                     const std::string& condition = "") override;
  bool remove_breakpoint(int breakpoint_id) override;
  bool enable_breakpoint(int breakpoint_id, bool enabled) override;
  std::vector<Breakpoint> get_breakpoints() const override;

  std::vector<StackFrame> get_call_stack() override;
  std::vector<Variable> get_local_variables(int frame_id = 0) override;
  std::optional<Variable> evaluate_expression(const std::string& expression,
                                              int frame_id = 0) override;

  int add_watch(const std::string& expression) override;
  bool remove_watch(int watch_id) override;
  std::vector<WatchExpression> get_watches() override;

  DebuggerState get_state() const override;
  SourceLocation get_current_location() const override;

  void set_event_handler(
      std::function<void(const DebugEvent&)> handler) override;

 private:
  std::string gdb_path_;
  std::string program_path_;
  DebuggerState state_ = DebuggerState::NOT_STARTED;
  SourceLocation current_location_;

  // GDB process management
  int gdb_process_id_ = -1;
  int stdin_pipe_[2];
  int stdout_pipe_[2];
  int stderr_pipe_[2];

  // Threading
  std::thread output_thread_;
  std::thread error_thread_;
  std::mutex state_mutex_;
  std::condition_variable state_cv_;
  bool should_stop_ = false;

  // Breakpoints and watches
  std::unordered_map<int, Breakpoint> breakpoints_;
  std::unordered_map<int, WatchExpression> watches_;
  int next_breakpoint_id_ = 1;
  int next_watch_id_ = 1;

  // Event handling
  std::function<void(const DebugEvent&)> event_handler_;

  // GDB communication
  bool start_gdb_process();
  bool stop_gdb_process();
  bool send_command(const std::string& command);
  std::string read_response();

  // Output parsing
  void process_gdb_output();
  void process_gdb_errors();
  DebugEvent parse_gdb_event(const std::string& output);
  std::vector<StackFrame> parse_backtrace(const std::string& output);
  std::vector<Variable> parse_variables(const std::string& output);
  Variable parse_variable(const std::string& line);

  // Helper methods
  std::string step_type_to_command(StepType type);
  std::string escape_gdb_string(const std::string& str);
};

// Debug Adapter Protocol (DAP) server
class DAPServer {
 public:
  explicit DAPServer(std::shared_ptr<IDebugger> debugger);
  ~DAPServer();

  // Server lifecycle
  bool start(int port = 0);  // 0 for stdio mode
  void stop();
  bool is_running() const;

  // DAP message handling
  void handle_message(const std::string& message);
  void send_response(const std::string& response);
  void send_event(const std::string& event);

 private:
  std::shared_ptr<IDebugger> debugger_;
  bool running_ = false;
  int port_ = 0;

  // Threading
  std::thread server_thread_;
  std::mutex message_mutex_;

  // DAP protocol handlers
  void handle_initialize(const nlohmann::json& request);
  void handle_launch(const nlohmann::json& request);
  void handle_attach(const nlohmann::json& request);
  void handle_disconnect(const nlohmann::json& request);
  void handle_set_breakpoints(const nlohmann::json& request);
  void handle_continue(const nlohmann::json& request);
  void handle_step_over(const nlohmann::json& request);
  void handle_step_into(const nlohmann::json& request);
  void handle_step_out(const nlohmann::json& request);
  void handle_pause(const nlohmann::json& request);
  void handle_stack_trace(const nlohmann::json& request);
  void handle_scopes(const nlohmann::json& request);
  void handle_variables(const nlohmann::json& request);
  void handle_evaluate(const nlohmann::json& request);

  // Event conversion
  void on_debug_event(const DebugEvent& event);
  nlohmann::json convert_stack_frame(const StackFrame& frame);
  nlohmann::json convert_variable(const Variable& variable);
  nlohmann::json convert_breakpoint(const Breakpoint& breakpoint);

  // Utilities
  std::string generate_request_id();
  void send_error_response(const std::string& request_id,
                           const std::string& message);
};

// Command-line debugger interface
class DebuggerCLI {
 public:
  explicit DebuggerCLI(std::shared_ptr<IDebugger> debugger);

  // Main interface
  int run(int argc, char* argv[]);
  void interactive_mode();

  // Command handlers
  void handle_command(const std::string& command);
  void print_help();
  void print_status();
  void print_call_stack();
  void print_local_variables();
  void print_breakpoints();
  void print_watches();

  // Event handling
  void on_debug_event(const DebugEvent& event);

 private:
  std::shared_ptr<IDebugger> debugger_;
  bool interactive_ = false;
  bool verbose_ = false;

  // Command parsing
  std::vector<std::string> parse_command(const std::string& input);
  void execute_command(const std::vector<std::string>& tokens);

  // Command implementations
  void cmd_run(const std::vector<std::string>& args);
  void cmd_break(const std::vector<std::string>& args);
  void cmd_continue(const std::vector<std::string>& args);
  void cmd_step(const std::vector<std::string>& args);
  void cmd_next(const std::vector<std::string>& args);
  void cmd_finish(const std::vector<std::string>& args);
  void cmd_print(const std::vector<std::string>& args);
  void cmd_watch(const std::vector<std::string>& args);
  void cmd_backtrace(const std::vector<std::string>& args);
  void cmd_info(const std::vector<std::string>& args);
  void cmd_list(const std::vector<std::string>& args);
  void cmd_quit(const std::vector<std::string>& args);

  // Utilities
  void print_source_context(const SourceLocation& location,
                            int context_lines = 5);
  std::string format_variable(const Variable& var, int indent = 0);
  std::string format_stack_frame(const StackFrame& frame);
};

// Debugger factory
class DebuggerFactory {
 public:
  enum class DebuggerType { GDB, LLDB, NATIVE };

  static std::shared_ptr<IDebugger> create_debugger(DebuggerType type);
  static DebuggerType detect_best_debugger();
  static std::vector<DebuggerType> get_available_debuggers();
};

// Debug symbol information
struct DebugSymbol {
  std::string name;
  std::string mangled_name;
  std::string type;
  std::string address;
  SourceLocation location;
  bool is_function = false;
  bool is_variable = false;
  bool is_type = false;
};

class SymbolTable {
 public:
  bool load_from_executable(const std::string& executable_path);
  bool load_from_debug_info(const std::string& debug_info_path);

  std::optional<DebugSymbol> find_symbol(const std::string& name) const;
  std::vector<DebugSymbol> find_symbols_at_location(
      const SourceLocation& location) const;
  std::optional<SourceLocation> get_symbol_location(
      const std::string& name) const;

  std::vector<std::string> get_function_names() const;
  std::vector<std::string> get_variable_names() const;
  std::vector<std::string> get_type_names() const;

 private:
  std::unordered_map<std::string, DebugSymbol> symbols_;
  std::unordered_map<std::string, std::vector<DebugSymbol>> location_map_;
};

}  // namespace sivert::debugger
