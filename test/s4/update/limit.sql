-- The module wide gets size.n definitions that use base.b, directly or not.
-- 64 of them are a chain, and each other one compares two of the chain. The
-- hashes come from sha3 of sqlite3.
CREATE TEMP TABLE wide(i INTEGER PRIMARY KEY, a TEXT, b TEXT, type TEXT, text TEXT, hash TEXT);
INSERT INTO wide
  WITH RECURSIVE link(i,a,text) AS (
    SELECT 1, hash, 'def _ : Bool := #'||hash||char(10) FROM names WHERE module='base' AND name='b'
    UNION ALL SELECT i+1, lower(hex(sha3('rumor-v1'||char(10)||text,256))),
      'def _ : Bool := #'||lower(hex(sha3('rumor-v1'||char(10)||text,256)))||char(10) FROM link WHERE i<64)
  SELECT i, a, a, 'Bool', text, lower(hex(sha3('rumor-v1'||char(10)||text,256))) FROM link;
INSERT INTO wide(i,a,b,type)
  SELECT 64*x.i+y.i, x.hash, y.hash, 'Path Bool #'||x.hash||' #'||y.hash FROM wide x, wide y;
DELETE FROM wide WHERE i>(SELECT n FROM size);
UPDATE wide SET text='law _ : '||type||' := refl'||char(10) WHERE text IS NULL;
UPDATE wide SET hash=lower(hex(sha3('rumor-v1'||char(10)||text,256))) WHERE hash IS NULL;
BEGIN;
INSERT INTO definitions(hash,type_hash,text)
  SELECT hash, lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))), text FROM wide;
INSERT INTO dependencies(owner,dep) SELECT hash,a FROM wide UNION SELECT hash,b FROM wide;
INSERT INTO modules(module) VALUES('wide');
INSERT INTO names(module,name,hash) SELECT 'wide','n'||i,hash FROM wide ORDER BY i;
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE module='wide' ORDER BY id;
COMMIT;
