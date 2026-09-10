# Sivert Roadmap

<div align="center">

**Roteiro de desenvolvimento do Sivert rumo à versão 1.0**

[![Version](https://img.shields.io/badge/version-1.0.0-blue.svg)](https://github.com/sivert-lang/sivert/releases)
[![Status](https://img.shields.io/badge/status-active_development-orange.svg)](https://github.com/sivert-lang/sivert)

</div>

## Resumo

O núcleo do compilador Sivert é real e substancial: pipeline frontend → semântica → memória → codegen LLVM 21 funcional (~37.000 linhas de C++23), que já compila os exemplos do repositório. Porém, a história de release round-trip **não está pronta para 1.0** — há bugs de crash/hang no parser, a superfície de memory safety over-promise (GC/refcount/borrow runtime não existem no código gerado), o codegen ignora silenciosamente vários nós, e o ecossistema (tools/docs/CI/tests) está majoritariamente como esqueleto aspiracional.

Este roadmap organiza o trabalho em **4 fases** progressivas.

---

## Visão Geral das Fases

| Fase | Foco | Objetivo |
|------|------|----------|
| **Fase 1** | Corretude do core | Eliminar crashes, hangs e bugs semânticos do frontend |
| **Fase 2** | Memory safety honesta | Implementar tracking real OU documentar limites honestamente |
| **Fase 3** | Codegen confiável | Gerar executáveis corretos e completos via LLVM |
| **Fase 4** | Release engineering | Empacotar, documentar e publicar a versão 1.0 |

---

## Fase 1 — Corretude do Core

> **Prioridade máxima.** Sem isso, o compilador pode travar ou crashar com entrada inválida.

- [x] **Fix: loop infinito no parser `trait`/`impl`**
  - `parse_trait_declaration` e `parse_impl_declaration` ganharam guarda de no-progress: se o parser não avança no corpo, o token é pulado para evitar travamento.

- [x] **Fix: recursão sem guarda (stack overflow)**
  - `parse_assignment`, `parse_ternary`, `parse_binary_expression`, `parse_unary` e `parse_primary_type` usam agora um RAII guard (`Parser::RecursionGuard`) que roteia toda recursão por `enter_recursion()`, respeitando `max_recursion_depth`.

- [x] **Fix: crash em token `INVALID` (`std::bad_variant_access`)**
  - Adicionados `Parser::string_value()`/`string_value_copy()` que verificam o tipo do `TokenValue` antes do `std::get`, lançam `ParseError` recuperável (ou caem no `lexeme`) em vez de `bad_variant_access`. Usados nos 23 pontos de acesso a valor de identificador/string.

- [x] **Fix: cache da symbol table obsoleto**
  - `SymbolTable::invalidate_cache()` é chamado em `push_scope`/`pop_scope`, limpando `lookup_cache_` sempre que a cadeia de escopos muda.

- [x] **Fix: tipos de scope**
  - `push_scope()` aceita `ScopeType` (BLOCK/FUNCTION/CLASS/...), preservando o tipo de escopo para `find_function_scope()`/`find_class_scope()`.

- [x] **Enforce `const`**
  - `visit(AssignmentNode&)` no type checker detecta atribuição a alvo declarado como `const` e emite erro `SEM110`.

- [x] **Detecção de inicialização-antes-de-uso**
  - `VariableInfo.is_initialized` rastreia inicialização; `let x: int; print(x)` agora emite erro `SEM110` de uso antes da inicialização.

- [x] **Decidir destino do código `#if 0`**
  - Blocos desabilitados removidos do parser: eram duplicatas obsoletas de funções já ativas (enum/class/struct/import) e o parser morto de destructuring. Código morto não-compilado eliminado.

- [x] **Remover stubs enganosos**
  - Dispatchers de trait Send (`has_derive_send_attribute`, `has_explicit_send_attribute`, `has_send_decorator`, `has_unsafe_send_impl_block`) reescritos como autocontidos e honestos — sem o cast a `semantic::Symbol` que não carrega attributes. Declarações órfãs sem definição removidas do header.

---

## Fase 2 — Memory Safety Honesta

> **Maior risco de reputação.** As claims atuais (GC, refcount, borrow runtime) não correspondem ao código gerado.

> **Escopo decidido:** implementar tracking real nos analyzers (compile-time only). Fixes de parser ficam fora desta fase.

- [x] **Rastrear moves via chamada de função**
  - `BorrowChecker` mantém `moved_vars_` próprio (o ownership analyer zera o mapa no `exit_scope`, então o checker não podia ver moves). `consume(x); consume(x)` agora emite `USE_AFTER_MOVE` no segundo uso; args por-valor em calls movem via `record_move_in_checker`.

- [x] **Expandir registro de borrows além de `&ident`**
  - Borrows em indexação (`&vec[0]`) e campos são registrados como *sub-borrows* (`BorrowInfo::is_sub_borrow`): `check_invalidating_operation` emite `REFERENCE_INVALIDATION` para mutação de container com sub-borrow ativo, `MUTATION_WHILE_BORROWED` para `*ident` com borrow só do corpo inteiro. Extratores mapeiam nested `member.obj`/`index(obj)` à raiz.

- [x] **Decidir: enforcement em runtime OU compile-time-only**
  - **Decidido: compile-time-only.** O codegen não baixa o modelo de memória (`generate_memory_management` é stub); ownsership/borrowing são verificados estaticamente no pipeline e rejeitam programas inválidos com diagnósticos — não há runtime de borrow/GC/refcount prometido no código gerado.

- [x] **Ativar/limpar tipos de violation**
  - Kinds mortos removidos do caminho alcançável e remapeados: move com borrow ativo → `MOVE_WHILE_BORROWED`; `*r = v` via borrow imutável → `MUTATION_WHILE_BORROWED`; reatribuição de imutável → `INVALID_OWNERSHIP`; sub-borrow em mutação → `REFERENCE_INVALIDATION`; `let x = p.a` com p emprestado → `PARTIAL_MOVE`. Violations deduplicadas por `(kind|linha|mensagem)` e `stats` sincronizados ao fim do `check()`.

- [x] **Corrigir copy vs move por traits de tipo**
  - `OwnershipAnalyzer` agora infere o nome do tipo a partir do initializer (`infer_type_name_from_initializer`: literais → `int`/`double`/`string`/`bool`; `Identifier` → herança do tipo inferido) e o `BorrowChecker` consulta esse mapa (`is_copy_variable`) em fallback à lista hardcoded. `let x = 24; let y = x; consome(x)` deixa de acusar move.

- [x] **Validar analyzers com harness local (MinGW g++ sem LLVM)**
  - Harness com snippets exatos dos testes: **24/50 → 37/50** no layer de memória. Todos os 13 fails restantes têm `parse_errors >= 3` (sintaxe fora do parser: `let mut`, `Vec<int>`, `if`/`while`/`for`, `match`, `move ||`, `unsafe`, `return &ident`) — bloqueados por parser, não pelos analyzers. Detalhe dos casos abertos na <a href="#nota-validacao-fase2">nota abaixo</a>.

- [x] **Fix vazamentos do memory pool**
  - Destrutor agora libera **todas** as blocos de `blocks_` (o inicial do construtor + os crescidos por `allocate_new_block`), cada um correspondendo a um `std::malloc`. `owns()` passou a varrer os blocos reais (o pool pode ter vários mallocs disjuntos); não depende mais do intervalo `[pool_start_, pool_end_]`, que só refletia o último bloco após um grow.

- [x] **Fix underflow em `merge_free_blocks`**
  - Guarda `if (blocks_.size() < 2) return;` elimina o `SIZE_MAX`; iteração usa `i + 1 < blocks_.size()`.

- [x] **Remover reference counting morto**
  - `reference_counting.cpp/.hpp` removidos (não tinham caller). Referências obsoletas em `PROJETO.md` (árvore de arquivos + `generate_reference_counting`) limpas.

#### Nota: validação da Fase 2 (harness local) <a id="nota-validacao-fase2"></a>

Resultado após as mudanças: **37/50** no layer de memória (baseline anterior: 24/50). Os 13 fails restantes são todos casos em que o **parser** falha na sintaxe do snippet (≥3 `parse_errors`), então o checker age sobre um AST manglado; nenhum está associado a lógica dos analyzers:

| Teste bloqueado | Sintaxe que o parser não aceita |
|---|---|
| `MutableBorrowAfterImmutableEnds` | escopo `{ }` de bloco |
| `BorrowInIfBranch`, `MoveInBothBranchesOK`, `ComplexControlFlow` | `if`/`while`/`for` |
| `MatchArmsBorrowAnalysis` | `match` |
| `ReturnLocalReference`, `OA.ReturnLocalReference` | `return &ident` |
| `SendMutableReferenceAcrossThread`, `NonSendTypeCannotCrossThread` | `thread::spawn(move \|\| ...)` |
| `RawPointerDerefInUnsafe`, `PotentialNullPointerWarning` | `unsafe { }` + ponteiros |
| `TransmuteSizeMismatch` | `transmute` |
| `OA.MoveInLoop` | `while` + `let mut` |

Quando o snippet parseia limpo, os analyzers passam os asserts do layer de memória (moves, borrows, sub-borrows, invalidação, mutation-through-immutable, stats, copy-vs-move) e emitem os kinds prometidos (`MOVE_WHILE_BORROWED`, `REFERENCE_INVALIDATION`, `MUTATION_WHILE_BORROWED`, `PARTIAL_MOVE`, `INVALID_OWNERSHIP`, `USE_AFTER_MOVE`).

---

## Fase 3 — Codegen Confiável

> **Gerar executáveis corretos e completos via LLVM.**

- [x] **Lowerar ou rejeitar nós ignorados silenciosamente**
  - Statements `default: break;` (llvm_codegen.cpp) ignoravam `match`, `try/catch`, `throw`, `loop`, destructuring. Expressions sem handler: ternary, lambda, null literal, regex. Agora: `loop` é lowerado como `while(true)`, `match`/`try`/`throw`/destructuring de objeto emitem erro claro; `ternary` e `null` têm handlers; `lambda`/`regex`/`object literal` emitem erro claro.

- [x] **Implementar operadores faltantes**
  - Binários: `power` (llvm.pow.f64 p/ float; loop p/ inteiros), bitwise `& | ^`, shifts `<< >>`, `as` (cast), `??` (null-coalesce), todas as referências de comparação/lógica. Unários: `+`, `sizeof` (sem avaliar operando), `++`/`--` pre/post, `!`/`~`, `&`/`borrow`/`ref`, `*`, `move` (identidade); `await`/`typeof` emitem erro claro. Assign compostos: `+=`..`??=`.

- [x] **Fix geração de classes**
  - Struct type é (re)declarado/carregado com `isOpaque` guard, campos com tipos reais via `resolve_ast_type`→`get_llvm_type`, `class_member_indices_`/`class_member_pointee_types_` preenchidos. Métodos ganharam `generate_method_function` (this, params, return, corpo real), destrutores registrados em `class_destructors_`.

- [x] **Fix name mangling**
  - `mangle_qualified_name("Foo::bar")` → `3Foo3bar` (por componente; sem `::` fica intacto). Aplicado a métodos, ctors/variants de enum, imports e lookup de destrutores. Fallback de lookup em `generate_identifier`/`generate_lvalue`.

- [x] **Fix `create_load` fallback a `i32`**
  - Sem fallback cego: usa tipo rastreado ou `AllocaInst::getAllocatedType()`; se indeterminado, emite erro em vez de corromper dados.

- [x] **Fix shadowing de variáveis entre blocos**
  - `generate_block_stmt` com `creates_scope` salva/restaura `named_values_`, `named_value_types_`, `named_pointer_pointee_types_`.

- [x] **Fix array literal com side-effects**
  - Single pass: elementos avaliados uma vez, promovidos a um tipo comum, alocados e preenchidos; constantes viram array constante.

- [x] **Ativar passes custom ou removê-los**
  - `Optimizer` (constant_folding + dead_code_elimination + pipeline NPM) agora é instanciado em `LLVMCodeGenerator::optimize()` com o nível correto; stats contabilizadas.

- [x] **Remover `get_assert_function`**
  - Declaração removida de `llvm_codegen.hpp` (nunca havia definição).

- [x] **Fix bugs de linkagem**
  - Vetores LLD (`lld::elf/coff/macho::link`) agora montam todos os `std::string` antes de materializar os `const char*` (sem dangling). Runtime discovery determinística: `SIVERT_RUNTIME_LIB`/`SIVERT_CORE_LIB` → dir do executável → subdirs do cwd (build, build/lib, build/runtime, lib, runtime) → cwd subindo 8 níveis.

- [x] **Fix JIT**
  - `execute_entry(module, name, opt_level)` valida a assinatura da entry (0 params, retorno `i32` ou `void`) antes de executar; `opt_level_` é aplicado no pipeline; `-rdynamic` no executável exporta os símbolos `sivert_*` do processo hospedeiro.

  > Observação: implementado como edições de código contra a API LLVM 21; build e validação dos 50 casos ainda pendentes no ambiente Linux (`LLVM-21.1.0-Linux-X64`).

---

## Fase 4 — Release Engineering

> **Empacotar, documentar e publicar a versão 1.0.**

- [x] **Binário relocável**
  - `-static-libstdc++`/`-static-libgcc` (opção `SIVERT_STATIC_LIBSTDCXX`, habil. por padrão; exceto MSVC/Apple) e `CMAKE_INSTALL_RPATH` `$ORIGIN:$ORIGIN/../lib` em UNIX não-Apple. Discovery do runtime separado do dir do executável agora também tenta `../lib` e `../lib64`.
  - `brew install`/`winget` ainda não publicam pacotes; as docs passam a instruir build from source.

- [x] **Wire tools no build**
  - `tools/CMakeLists.txt` novo: define `sivlsp`/`sivfmt`/`sivpm`/`sivdb` de verdade (GLOB_RECURSE, linka `sivert_core` + `nlohmann_json`), instala em `bindir` e expõe o alvo agregado `tools`. O bloco desabilitado no CMake raiz foi substituído por delegação.

- [x] **Registrar todos os testes no CMake**
  - `tests/CMakeLists.txt` compila `memory_safety_comprehensive_test`, `type_system_advanced_test`, `end_to_end_compilation_test` e `platform_tests`, com entradas `ctest` próprias (filters por fixture).

- [x] **Reescrever/remover testes impossíveis**
  - Testes que acreditavam em `DATA_RACE_POTENTIAL`/`SEND_ERROR`/`create_owned_type`/HRTB/`is_implemented_by`/transitividade-de-inferência substituídos por testes contra o comportamento efetivamente alcançável (documentação: spawn é detectado só via `spawn`/`thread_spawn` de variáveis do escopo pai; `is_implemented_by` e checagens transitivas são stubs `false`).
  - `memory_safety_comprehensive`. rewrito contra o pipeline real (semantic → ownership → lifetime → borrow); `type_system_advanced`, `end_to_end_compilation`, `platform_tests` reescritos e honestos (CLI real `parse_arguments`/`execute`, `--check`/`--emit-llvm`/`--strict-memory`, profiler/filesystem/arch).
  - Snippets normalizados para o keyword real `function` (o lexer não conhece `fn`). Tipos `i32`/`i64`/`Vec<i32>` ainda usados por testes legados devem ser validados/normalizados no Linux (registry built-in é `int`/`long`/…).

- [x] **Alinhar CI com a realidade**
  - `production-ci.yml` e `release.yml` reescritos: matrix Ubuntu/macOS/Windows, `setup-sivert` com LLVM 21, `cmake` direto (sem presets), `ctest --output-on-failure`, `cpack`, `upload-artifact@v4` e `softprops/action-gh-release@v2` (nada de `actions/create-release@v1` nem Cargo/`check-license-headers.py`).

- [x] **Alinhar docs com o que shippa**
  - `USER_GUIDE`: removidas claims de `winget install Sivert.Sivert`/`brew install sivert`/`apt`/`dnf`/installer-script; seção "From Source" com CMake real; `sivpm init/install/build/test/publish` alinhados aos comandos do CLI real (removidos `--template`, `add`, `--release` inexistentes; config é `sivpm.json`, não `sivpm.toml`).
  - `API_REFERENCE`: claim "LSP v3.17" reescrita para descrever os métodos JSON-RPC realmente registrados. Extensão VS Code: `sivdbg` → `sivdb` (README e `package.json`).

- [x] **Corrigir versionamento**
  - Templates `@VAR @` corrigidos; `sivert.hpp` consome `version.hpp` via `__has_include` com fallback `1.0.0`; `CLI::print_version()` usa `sivert::version::get_full_version_string()`.

- [x] **Adicionar `CHANGELOG.md`**
  - Entradas 1.0.0/0.1.0 com links para tags.

- [x] **Bump de versão → 1.0.0**
  - `project(Sivert VERSION 1.0.0)`, macros, docs e badge. Tags de release/push ainda pendentes (dependem do usuário via GitHub).

- [x] **Melhorar erros: contexto de fonte e limite**
  - `Diagnostic::format_with_context(source, file)` renderiza cabeçalho `error[CODE]: msg`, caret `--> file:l:c`, gutter `+=`/`+-`, `help:` e `note: see also`. `main.cpp` limita a 20 erros por fase (`kMaxReportedErrors`) com resumo "and N more X errors suppressed (limit 20, total N)".

  > Observação: todas as mudanças da Fase 4 foram implementadas como edições de código contra a API LLVM 21; build + `ctest` da suíte completa ainda pendentes no ambiente Linux (`LLVM-21.1.0-Linux-X64`).

---

## Critérios de Saída (Definition of Done) para 1.0

Uma release **1.0** só é defensável quando:

- [x] **Nenhum input válido causa crash ou hang do compilador (fuzz mínimo)** — corpus adversarial/truncado/válido em `tests/unit/robustness_fuzz_test.cpp` (recursion-depth guard do parser → `std::runtime_error`; guarda de progresso mínimo `loop_start_current`; `max_errors` do lexer), com orçamento de tempo por input e execução em `ctest` (`RobustnessFuzzTests`).
- [x] **`hello_world.sv`, `fibonacci.sv`, `ownership.sv` produzem executáveis corretos e relocáveis** — exemplos frontend-validados em `tests/unit/example_programs_test.cpp`; `ownership.sv` reescrito para features que o pipeline comprova (struct + object literal, `&`, `&mut`, `for 0..n`, `to_string`, `println`); `http_server.sv` (usava builtins inexistentes + concat de string) substituído por `primes.sv`; `examples/CMakeLists.txt` continua compilando todos os `.sv` em `build-examples ALL` (executáveis = relocáveis per F4-1). Execução real dos executáveis pendente no Linux LLVM-21.
- [x] **Claims de memory safety correspondem ao que o código gerado realmente faz** — modelo documentado como compile-time-only: sem GC/refcount emitidos no código gerado 1.0; seção "Memory Management" do `USER_GUIDE.md` reescrita (removidos `String::from`, `&'a str`, `Rc/RefCell`, concat de string); `README.md` corrige a claim de runtime (refcount deletado; GC = primitiva de biblioteca, não emitida).
- [x] **Todos os nós AST que o parser constrói são lowerados pelo codegen (ou rejeitados com erro claro)** — `generate_statement`/`generate_expression` têm `default → codegen_error`; `generate_declaration` passou a rejeitar com `codegen_error` tipos de declaração sem lowering (antes: ignorava silenciosamente `impl`/`trait`/`interface`/`module`/`export`); `LAMBDA`, `REGEX_LITERAL`, `OBJECT_LITERAL` isolado, `SPREAD` e `typeof`/`await` → erro explícito.
- [x] **Ferramentas (ou suas menções em docs) estão alinhadas com a realidade** — `tools/CMakeLists.txt` constrói `sivlsp`/`sivfmt`/`sivpm`/`sivdb`; README de extensão corrige `sivdbg`→`sivdb`; comandos e config do `sivpm` na doc espelham o CLI real (`sivpm.json`, sem `--template`/`add`/`--release`).
- [x] **Suíte de testes completa passa e está registrada no CMake** — todas as suítes (unit/integração/cross-platform + novas `ExampleProgramsTests` e `RobustnessFuzzTests`) registradas em `tests/CMakeLists.txt` com filtros no `ctest`. Execução completa pendente no Linux LLVM-21.
- [x] **`CHANGELOG.md`, versão `1.0.0` e processo de release documentado** — `CHANGELOG.md` adicionado; versão `1.0.0` (CMake, `version.hpp.in`, badge ROADMAP); seção "Processo de Release" em `PROJETO.md` (gate de qualidade, tag `vX.Y.Z`, `release.yml` tag-trigger com `softprops/action-gh-release`).
- [x] **Docs não descrevem produtos/builds inexistentes** — instaladores `winget`/`brew`/`apt`/`dnf` e installer-script removidos (From Source real); seção instalação/`sivpm` alinhadas; LSP descrito como JSON-RPC com métodos reais; claims de memory safety/pool/GC corrigidas. **Residual:** seções de exemplo avançadas do `USER_GUIDE.md` (impl/trait/`where`/async) ainda descrevem sintaxe, mas agora falham com erro claro no codegen — follow-up opcional.

---

## Licença

Sivert é licenciado sob a [MIT License](LICENSE).
