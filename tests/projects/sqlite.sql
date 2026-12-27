-- A workload for SQLite's shell; sqlite.out is what a build by gcc prints.
CREATE TABLE t(id INTEGER PRIMARY KEY, k INT, name TEXT, x REAL);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 60000)
INSERT INTO t SELECT i, (i * 7919) % 10007, 'name' || (i % 977), i * 0.37 FROM n;
CREATE INDEX tk ON t(k);
CREATE INDEX tn ON t(name, x);
SELECT count(*), sum(k), round(sum(x), 3), min(name), max(name) FROM t;
SELECT k, count(*) c FROM t GROUP BY k ORDER BY c DESC, k LIMIT 5;
SELECT a.id, b.id FROM t a JOIN t b ON a.k = b.k AND a.id < b.id ORDER BY a.id, b.id LIMIT 5;
UPDATE t SET x = x * -1.5 WHERE k % 3 = 0;
DELETE FROM t WHERE id % 5 = 0;
SELECT count(*), round(sum(x), 3), round(avg(x), 6), total(k) FROM t;
SELECT name, round(sum(x) OVER (PARTITION BY name ORDER BY id), 2) FROM t WHERE k < 40 ORDER BY id LIMIT 8;
SELECT printf('%d %5.2f %e %g %s %x', 42, 3.14159, 12345.678, 0.0001, 'text', 255), 1e300 * 10, -7 / 2, -7 % 3, 9223372036854775807 + 1;
SELECT hex(substr(quote(zeroblob(4)), 1, 5)), upper('abc'), replace('banana', 'an', '-'), instr('hello', 'lo'), 0.1 + 0.2, 1.0 / 3;
SELECT group_concat(v, '|') FROM (SELECT DISTINCT k % 11 v FROM t ORDER BY v);
SELECT json_extract('{"a":[1,2,{"b":3.5}]}', '$.a[2].b'), date('2024-02-29', '+1 year'), strftime('%j', '2024-12-31');
SELECT count(*) FROM t WHERE name GLOB 'name9*' AND name LIKE '%5';
EXPLAIN QUERY PLAN SELECT * FROM t WHERE k = 5 ORDER BY name;
BEGIN; DELETE FROM t; ROLLBACK;
VACUUM;
PRAGMA integrity_check;
SELECT count(*) FROM t;
