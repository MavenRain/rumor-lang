-- A write that stops in the middle. The cache is small, so SQLite writes
-- changed pages to the store before the transaction ends. The two copies are
-- the files that a crash at this point leaves. Run in the S4 build folder.
.open hot.live
PRAGMA foreign_keys=OFF;
PRAGMA cache_size=50;
PRAGMA cache_spill=50;
INSERT INTO history(id,hash) WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<20000) SELECT names.id,names.hash FROM n,names WHERE names.id=1;
BEGIN IMMEDIATE;
INSERT INTO modules VALUES('ghost');
INSERT INTO names(module,name,hash) SELECT 'ghost','ghost',min(hash) FROM definitions;
UPDATE history SET hash=(SELECT max(hash) FROM definitions WHERE hash<>history.hash);
.shell cp hot.live hot.db
.shell cp hot.live-journal hot.db-journal
ROLLBACK;
