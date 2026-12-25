-- The resolved texts of size-hash.rumor, written by hand. The hashes come from
-- sha3 of sqlite3, and never from langc. A size parameter has the name of a
-- variable. The type of a size family starts with its size parameters.
CREATE TABLE item(line INTEGER, name TEXT, text TEXT, type TEXT);
CREATE VIEW made AS SELECT line, name,
  lower(hex(sha3('rumor-v1'||char(10)||text||char(10),256))) AS hash,
  lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))) AS type_hash FROM item;
INSERT INTO item VALUES
 (1,'n','def _ : Fin 2 := 0','Fin 2'),
 (3,'F','def _ (_v0 : Size) : Fin 2 := _v0','(_v0 : Size) : Fin 2');
-- F has a size with the name n. G uses the item n.
INSERT INTO item SELECT 5,'G','def _ (_v0 : Size) : Fin 2 := #'||hash,'(_v0 : Size) : Fin 2' FROM made WHERE name='n';
INSERT INTO item SELECT 7,'H','def _ (_v0 : Size) (_v1 : Size) : Fin 2 := #'||hash||' (mul 2 _v0)',
  '(_v0 : Size) (_v1 : Size) : Fin 2' FROM made WHERE name='F';
INSERT INTO item SELECT 9,'same','law _ (_v0 : Size) (_v1 : Size) : Path (Fin 2) (#'||hash||' _v0) _v1 := refl',
  '(_v0 : Size) (_v1 : Size) : Path (Fin 2) (#'||hash||' _v0) _v1' FROM made WHERE name='F';
SELECT hash||' '||type_hash||' '||name FROM made ORDER BY line;
