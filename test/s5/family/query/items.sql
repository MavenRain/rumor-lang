-- The stored items of base.rumor and caller.rumor, and the questions about them
-- with their answers, written by hand. The hashes come from sha3 of sqlite3, and
-- never from langc.
CREATE TABLE item(id INTEGER PRIMARY KEY, name TEXT, text TEXT, type TEXT);
CREATE VIEW made AS SELECT id, name, text, type,
  lower(hex(sha3('rumor-v1'||char(10)||text||char(10),256))) AS hash,
  lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))) AS type_hash FROM item;
INSERT INTO item VALUES
 (1,'base.K','def _ : Fin 3 := 1','Fin 3'),
 (2,'base.F','def _ (_v0 : Size) : Type := Fin _v0','(_v0 : Size) : Type');
INSERT INTO item SELECT 3,'base.G',
  'def _ (_v0 : Size) (_v1 : Size) : Type := #'||hash||' (plus _v0 _v1)',
  '(_v0 : Size) (_v1 : Size) : Type' FROM made WHERE name='base.F';
INSERT INTO item VALUES
 (4,'base.H','def _ (_v0 : Size) : Type := Fin (plus _v0 1)','(_v0 : Size) : Type');
INSERT INTO item SELECT 5,'base.L',
  'law _ (_v0 : Size) : Path (#'||f.hash||' 3) #'||k.hash||' 1 := refl',
  '(_v0 : Size) : Path (#'||f.hash||' 3) #'||k.hash||' 1'
  FROM made f, made k WHERE f.name='base.F' AND k.name='base.K';
INSERT INTO item VALUES (6,'base.T','def _ : Type := Fin 3','Type');
INSERT INTO item SELECT 7,'caller.c','def _ : #'||hash||' 1 2 := 2','#'||hash||' 1 2' FROM made WHERE name='base.G';
INSERT INTO item SELECT 8,'caller.d','def _ : Fin 3 := #'||hash,'Fin 3' FROM made WHERE name='caller.c';
-- The rows of the store.
CREATE VIEW stored AS SELECT hash||' '||type_hash||' '||name AS line FROM made ORDER BY id;

-- The questions. The column how is the way to write the item.
CREATE TABLE ask(id INTEGER PRIMARY KEY, form TEXT, item TEXT, how TEXT);
INSERT INTO ask VALUES
 (1,'name','base.F','name'),
 (2,'name','base.G','name'),
 (3,'hash','base.F','#hash'),
 (4,'hash','base.L','hash'),
 (5,'type','base.F','name'),
 (6,'type','base.G','#hash'),
 (7,'type','base.L','name'),
 (8,'refs','base.F','name'),
 (9,'refs','base.L','name'),
 (10,'refs','caller.c','name'),
 (11,'callers','base.F','name'),
 (12,'callers','base.K','name'),
 (13,'callers','base.G','#hash'),
 (14,'dependents','base.F','name'),
 (15,'dependents','base.K','name'),
 (16,'affected','base.F','name'),
 (17,'affected','base.K','name'),
 (18,'history','base.G','name'),
 (19,'find-by-signature','base.F','type hash'),
 (20,'find-by-signature','base.G','type hash'),
 (21,'find-by-signature','base.L','type hash'),
 (22,'find-by-signature','base.T','type hash');
CREATE VIEW question AS SELECT ask.id AS id, form||' '||CASE how WHEN 'name' THEN item WHEN '#hash' THEN '#'||hash
  WHEN 'hash' THEN hash ELSE type_hash END AS line FROM ask JOIN made ON name=item ORDER BY ask.id;

-- The questions that read the row of base.F when text.sql or type.sql changes
-- it. A % is for both files.
CREATE TABLE reader(id INTEGER, damage TEXT);
INSERT INTO reader VALUES (1,'%'), (3,'%'), (5,'%'), (8,'%'), (9,'%'), (11,'%'), (14,'%'), (16,'%'), (19,'text'), (22,'type');

-- The items of each answer. The question 8 has none. An answer has the order of
-- the level and then of the hash. Only an answer of affected has more levels.
CREATE TABLE found(ask INTEGER, level INTEGER, item TEXT);
INSERT INTO found VALUES
 (1,1,'base.F'),
 (2,1,'base.G'),
 (3,1,'base.F'),
 (4,1,'base.L'),
 (5,1,'base.F'),
 (6,1,'base.G'),
 (7,1,'base.L'),
 (9,1,'base.F'), (9,1,'base.K'),
 (10,1,'base.G'),
 (11,1,'base.G'), (11,1,'base.L'),
 (12,1,'base.L'),
 (13,1,'caller.c'),
 (14,1,'base.G'), (14,1,'base.L'), (14,1,'caller.c'), (14,1,'caller.d'),
 (15,1,'base.L'),
 (16,1,'base.G'), (16,1,'base.L'), (16,2,'caller.c'), (16,3,'caller.d'),
 (17,1,'base.L'),
 (18,1,'base.G'),
 (19,1,'base.F'), (19,1,'base.H'),
 (20,1,'base.G'),
 (21,1,'base.L'),
 (22,1,'base.T');
CREATE VIEW shown AS SELECT found.ask, level, hash, CASE form
  WHEN 'type' THEN '{"type_hash":"'||type_hash||'","type":"'||type||'"}'
  WHEN 'history' THEN '{"hash":"'||hash||'"}'
  ELSE '{"hash":"'||hash||'","type_hash":"'||type_hash||'","kind":"'||substr(text,1,3)||'","names":["'||name||'"]'
    ||CASE form WHEN 'hash' THEN ',"text":"'||text||'\n"' ELSE '' END||'}'
  END AS json FROM found JOIN ask ON ask.id=found.ask JOIN made ON name=found.item;
CREATE VIEW answer AS SELECT '{"schema":"rumor-query-v1","ok":true,"form":"'||form||'","rows":['
  ||coalesce((SELECT group_concat(json) FROM (SELECT json FROM shown WHERE shown.ask=ask.id ORDER BY level,hash)),'')
  ||'],"diagnostics":[]}' AS line FROM ask ORDER BY id;
