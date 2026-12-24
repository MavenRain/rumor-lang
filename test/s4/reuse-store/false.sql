-- The name truth gets a false law. Its content hash and type hash are correct.
INSERT INTO definitions(hash,type_hash,text)
SELECT lower(hex(sha3('rumor-v1'||char(10)||'law _ : '||type||' := refl'||char(10),256))),
       lower(hex(sha3('rumor-type-v1'||char(10)||type||char(10),256))),
       'law _ : '||type||' := refl'||char(10)
FROM (SELECT 'Path Bool #'||hash||' false' AS type FROM definitions WHERE text='def _ : Bool := true'||char(10));
INSERT INTO dependencies(owner,dep)
SELECT (SELECT hash FROM definitions ORDER BY rowid DESC LIMIT 1),hash FROM definitions WHERE text='def _ : Bool := true'||char(10);
UPDATE names SET hash=(SELECT hash FROM definitions ORDER BY rowid DESC LIMIT 1) WHERE name='truth';
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE name='truth';
