# Atlas DB

Atlas DB é um pequeno banco de dados key-value escrito em C++17. Ele possui uma CLI, persistência em arquivo append-only, índice hash em memória, testes unitários, smoke tests da CLI e um benchmark simples.

O projeto é intencionalmente compacto. A ideia é demonstrar estruturas de dados, I/O binário em arquivos, recuperação por replay de log, organização de projeto, CMake, testes e medição básica de performance.

## Funcionalidades

- Comandos `put`, `get`, `delete` e `compact`.
- Persistência append-only com tombstones para exclusões.
- Índice em memória com `std::unordered_map`, reconstruído na inicialização.
- Tratamento defensivo para headers inválidos e registros truncados.
- Testes unitários com Catch2 via CMake `FetchContent`.
- Presets CMake multiplataforma para desenvolvimento local.

## Build

Requisitos:

- CMake 3.24 ou mais recente.
- Um compilador com suporte a C++17.
- Ninja para usar os presets fornecidos.
- Acesso à internet na primeira configuração, porque o Catch2 é baixado pelo CMake.

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev --output-on-failure
```

Para uma build otimizada:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

## CLI

```bash
atlasdb --db data/atlas.db put user:1 "Ada Lovelace"
atlasdb --db data/atlas.db get user:1
atlasdb --db data/atlas.db delete user:1
atlasdb --db data/atlas.db compact
```

Códigos de saída:

- `0`: comando executado com sucesso.
- `1`: uso inválido, erro de I/O ou arquivo de banco corrompido.
- `2`: chave não encontrada.

O comando `get` imprime apenas o valor armazenado no stdout quando a chave existe. Valores com espaços devem ser passados entre aspas no shell.

## Formato De Armazenamento

Todo arquivo de banco começa com:

```text
ATLASDB1\n
```

Depois do header, cada registro é anexado no seguinte formato:

```text
op:         1 byte  ('P' for put, 'D' for delete)
key_size:   uint32  little-endian
value_size: uint32  little-endian
key:        key_size bytes
value:      value_size bytes
```

A recuperação na inicialização faz replay do log inteiro do início ao fim. A última escrita vence, e registros de delete removem chaves do índice em memória.

O comando `compact` grava um arquivo temporário contendo apenas as chaves vivas, substitui o arquivo antigo do banco e reabre o writer append-only.

## API Da Biblioteca

```cpp
#include <atlasdb/database.hpp>

atlasdb::Database db("data/atlas.db");
db.put("language", "C++");

if (auto value = db.get("language")) {
    // use *value
}

db.erase("language");
db.compact();
```

## Benchmark

```bash
atlasdb_bench --db data/bench.db --ops 100000 --value-size 64 --seed 42
```

Exemplo de saída:

```text
Atlas DB benchmark
db=data/bench.db
ops=100000
value_size=64
seed=42
put      ops=100000 time_ms=...
get      ops=100000 time_ms=...
delete   ops=50000 time_ms=...
total    ops=250000 time_ms=...
hits=100000
file_size_bytes=...
final_keys=50000
```

O benchmark remove o arquivo de banco informado antes de executar, para que os resultados não dependam de estado anterior.

## Estrutura Do Projeto

```text
include/atlasdb/     Headers públicos
src/                 Implementação do banco e da CLI
tests/               Testes unitários e smoke tests da CLI
bench/               Executável de benchmark simples
examples/            Exemplos manuais da CLI
.github/workflows/   Pipeline de CI
```

## Limitações

O Atlas DB v1 é orientado a uso single-process e single-thread. Ele não implementa transações, compressão, criptografia, rede, prefix scans, múltiplas tabelas ou garantias de `fsync` no nível do sistema operacional.
