-- two and far use each other, free uses itself, and the text of one definition
-- starts with a word that is not def, law or contract.
INSERT INTO dependencies SELECT a.hash,b.hash FROM names a,names b WHERE a.name='two' AND b.name='far';
INSERT INTO dependencies SELECT hash,hash FROM names WHERE name='free';
INSERT INTO definitions SELECT lower(hex(sha3('rumor-v1'||char(10)||text,256))),'4080d5640d93a0cafa744cec497214b907f0438d5794f44c51ef03ab55e0c9f3',text FROM (SELECT 'axiom _ : Bool := true'||char(10) AS text);
