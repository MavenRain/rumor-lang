-- Questions about the store of same.sql and their answers, written by hand. The
-- form hash gives the value, and the form type gives the type.
CREATE TABLE ask(id INTEGER PRIMARY KEY, form TEXT, item TEXT);
INSERT INTO ask VALUES
 (1,'hash','base.F'),(2,'hash','base.low'),(3,'hash','base.place'),(4,'type','base.low'),
 (5,'type','user.five'),(6,'type','user.back'),(7,'name','user.sum'),(8,'refs','base.low'),
 (9,'callers','base.low'),(10,'find-by-signature','base.F');
CREATE VIEW known AS SELECT module||'.'||name AS item, substr(text,1,length(text)-1) AS text, type, hash, type_hash
  FROM step JOIN made USING(key);
CREATE VIEW question AS SELECT form||' '||CASE form WHEN 'hash' THEN hash WHEN 'find-by-signature' THEN type_hash
  ELSE item END AS line FROM ask JOIN known USING(item) ORDER BY id;

-- The items of each answer. An answer has the order of the hash.
CREATE TABLE found(ask INTEGER, item TEXT);
INSERT INTO found VALUES
 (1,'base.F'),(2,'base.low'),(3,'base.place'),(4,'base.low'),(5,'user.five'),(6,'user.back'),(7,'user.sum'),
 (8,'base.B'),(8,'base.F'),(9,'user.back'),(9,'user.wrap'),(10,'base.B'),(10,'base.F');
CREATE VIEW shown AS SELECT ask, hash, CASE form
  WHEN 'type' THEN '{"type_hash":"'||type_hash||'","type":"'||type||'"}'
  ELSE '{"hash":"'||hash||'","type_hash":"'||type_hash||'","kind":"'||substr(text,1,3)||'","names":["'||found.item||'"]'
    ||CASE form WHEN 'hash' THEN ',"text":"'||text||'\n"' ELSE '' END||'}'
  END AS json FROM found JOIN ask ON ask.id=found.ask JOIN known ON known.item=found.item;
CREATE VIEW reply AS SELECT '{"schema":"rumor-query-v1","ok":true,"form":"'||form||'","rows":['
  ||(SELECT group_concat(json) FROM (SELECT json FROM shown WHERE shown.ask=ask.id ORDER BY hash))
  ||'],"diagnostics":[]}' AS line FROM ask ORDER BY id;
