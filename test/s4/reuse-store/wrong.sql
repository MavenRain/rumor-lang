-- A second law has the type of truth and a wrong proof. Its hashes are correct.
INSERT INTO definitions(hash,type_hash,text)
SELECT lower(hex(sha3('rumor-v1'||char(10)||law,256))),type_hash,law
FROM (SELECT l.type_hash,replace(l.text,':= refl',':= #'||d.hash) AS law FROM definitions l,definitions d
      WHERE l.text LIKE '% true := refl_' AND d.text='def _ : Bool := true'||char(10));
INSERT INTO dependencies(owner,dep)
SELECT (SELECT hash FROM definitions ORDER BY rowid DESC LIMIT 1),hash FROM definitions WHERE text='def _ : Bool := true'||char(10);
INSERT INTO names(module,name,hash) SELECT 'shared','wrong',hash FROM definitions ORDER BY rowid DESC LIMIT 1;
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE name='wrong';
