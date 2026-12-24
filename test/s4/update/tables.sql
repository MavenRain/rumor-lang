-- The expected store and the expected answer of one update. Each want.sql
-- fills these tables by hand. The hashes come from sha3 of sqlite3, and never
-- from langc.
--
-- item: one version of a definition as its resolved text. {a}, {b} and {c}
-- are the hashes of the items that the columns a, b and c name.
CREATE TABLE item(key TEXT PRIMARY KEY, word TEXT, type TEXT, value TEXT,
  a TEXT DEFAULT '', b TEXT DEFAULT '', c TEXT DEFAULT '');
CREATE TABLE made(key TEXT PRIMARY KEY, type TEXT, value TEXT, text TEXT, hash TEXT, type_hash TEXT);
CREATE TRIGGER resolve AFTER INSERT ON item BEGIN
  INSERT INTO made(key,type,value) VALUES(new.key,new.type,new.value);
  UPDATE made SET type=replace(type,'{a}',(SELECT '#'||hash FROM made WHERE key=new.a)),
    value=replace(value,'{a}',(SELECT '#'||hash FROM made WHERE key=new.a)) WHERE key=new.key AND new.a<>'';
  UPDATE made SET type=replace(type,'{b}',(SELECT '#'||hash FROM made WHERE key=new.b)),
    value=replace(value,'{b}',(SELECT '#'||hash FROM made WHERE key=new.b)) WHERE key=new.key AND new.b<>'';
  UPDATE made SET type=replace(type,'{c}',(SELECT '#'||hash FROM made WHERE key=new.c)),
    value=replace(value,'{c}',(SELECT '#'||hash FROM made WHERE key=new.c)) WHERE key=new.key AND new.c<>'';
  UPDATE made SET text=new.word||' _ : '||type||' := '||value||char(10) WHERE key=new.key;
  UPDATE made SET hash=lower(hex(sha3('rumor-v1'||char(10)||text,256))),
    type_hash=lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))) WHERE key=new.key;
END;

-- file: the items of the new file, by line. step: the names before the update.
-- loose: a definition without a name, before (0) or after (1) the update.
-- empty: a module without names.
CREATE TABLE file(line INTEGER, name TEXT, key TEXT);
CREATE TABLE step(module TEXT, name TEXT, key TEXT);
CREATE TABLE loose(n INTEGER, key TEXT);
CREATE TABLE empty(module TEXT);

-- said: the lists of an accepted update. Its rows are also the new name rows.
-- verdict: the refusal. An empty column is not compared. counter: optional, and
-- NULL in reused is not compared.
CREATE TABLE said(kind TEXT, level INTEGER, module TEXT, name TEXT, old TEXT, new TEXT);
CREATE TABLE verdict(code TEXT, place TEXT, named TEXT, why TEXT);
CREATE TABLE counter(round INTEGER, checked INTEGER, reused INTEGER);
CREATE TABLE answer(round INTEGER, doc TEXT, err TEXT);

CREATE VIEW move AS SELECT 0 AS n, rowid AS at, module, name, key FROM step
  UNION ALL SELECT 1, 1000+rowid, module, name, new FROM said;
CREATE VIEW phase AS SELECT 0 AS p UNION ALL SELECT 1;
CREATE VIEW stored AS SELECT DISTINCT p, key FROM phase
  JOIN (SELECT n, key FROM move UNION SELECT n, key FROM loose) ON n<=p;
CREATE VIEW dump AS
  SELECT p, 1 AS part, module AS place, 0 AS at, 'module '||module AS line
    FROM phase JOIN (SELECT n, module FROM move UNION SELECT 0, module FROM empty) ON n<=p
  UNION SELECT p, 2, hash, 0, 'definition '||hash||' '||type_hash||' '||text
    FROM stored JOIN made USING(key)
  UNION SELECT p, 3, o.hash||d.hash, 0, 'dependency '||o.hash||' '||d.hash
    FROM stored JOIN item USING(key) JOIN made o USING(key) JOIN made d ON d.key IN (item.a,item.b,item.c)
  UNION SELECT p, 4, module||'.'||name, 0, 'name '||module||'.'||name||' '||hash
    FROM phase JOIN move ON n<=p JOIN made USING(key)
    WHERE move.at=(SELECT max(m.at) FROM move m WHERE m.module=move.module AND m.name=move.name AND m.n<=p)
  UNION SELECT p, 5, module||'.'||name, move.at, 'history '||module||'.'||name||' '||hash
    FROM phase JOIN move ON n<=p JOIN made USING(key);

CREATE VIEW told AS SELECT kind, level, module, name, o.hash AS old, n.hash AS new
  FROM said LEFT JOIN made o ON o.key=said.old JOIN made n ON n.key=said.new;
CREATE VIEW list AS
  SELECT 'added' AS kind, json_group_array(json(entry)) AS entries FROM
    (SELECT json_object('name',module||'.'||name,'hash',new) AS entry FROM told WHERE kind='added' ORDER BY module,name)
  UNION ALL SELECT 'changed', json_group_array(json(entry)) FROM
    (SELECT json_object('name',module||'.'||name,'old',old,'new',new) AS entry FROM told WHERE kind='changed' ORDER BY module,name)
  UNION ALL SELECT 'affected', json_group_array(json(entry)) FROM
    (SELECT json_object('name',module||'.'||name,'old',old,'new',new) AS entry FROM told WHERE kind='affected' ORDER BY level,old,module,name);
