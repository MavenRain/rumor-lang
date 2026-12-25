-- The resolved texts of the items of this folder, written by hand. The hashes
-- come from sha3 of sqlite3, and never from langc. The hashes in the .rows,
-- .sql and .rumor files of this folder are the output of this file.
CREATE TABLE item(line INTEGER, name TEXT, text TEXT, type TEXT);
CREATE VIEW made AS SELECT line, name,
  lower(hex(sha3('rumor-v1'||char(10)||text||char(10),256))) AS hash,
  lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))) AS type_hash FROM item;
-- The rows of the store.
INSERT INTO item VALUES
 (1,'never.F','law _ (_v0 : Size) : Path (Fin 2) 0 1 := refl','(_v0 : Size) : Path (Fin 2) 0 1'),
 (2,'stored.F','def _ (_v0 : Size) : Type := box (grid 0) _v0','(_v0 : Size) : Type'),
 (3,'stored.later','def _ : Fin 5 := 4','Fin 5');
INSERT INTO item SELECT 4,'user.c','def _ : #'||hash||' 1 := 1','#'||hash||' 1' FROM made WHERE name='stored.F';
-- The rows that another program writes. The hashes are correct.
INSERT INTO item VALUES
 (5,'open-name','def _ (_v0 : Size) : Fin 2 := nope','(_v0 : Size) : Fin 2'),
 (6,'true-row family','law _ (_v0 : Size) : Path (Fin 2) 1 1 := refl','(_v0 : Size) : Path (Fin 2) 1 1');
INSERT INTO item SELECT 7,'true-row','law _ : Path (Fin 2) 1 1 := #'||hash||' 0','Path (Fin 2) 1 1' FROM made WHERE name='true-row family';
INSERT INTO item SELECT 8,'false-row','law _ : Path (Fin 2) 0 1 := #'||hash||' 0','Path (Fin 2) 0 1' FROM made WHERE name='never.F';
SELECT hash||' '||type_hash||' '||name FROM made ORDER BY line;
