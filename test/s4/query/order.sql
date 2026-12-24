-- one uses free, two has no name, and a contract has no name. The longest path
-- from free to both goes through two, as the path to far does.
INSERT INTO dependencies SELECT a.hash,b.hash FROM names a,names b WHERE a.name='one' AND b.name='free';
DELETE FROM history WHERE id=(SELECT id FROM names WHERE name='two');
DELETE FROM names WHERE name='two';
INSERT INTO definitions SELECT lower(hex(sha3('rumor-v1'||char(10)||text,256))),'4080d5640d93a0cafa744cec497214b907f0438d5794f44c51ef03ab55e0c9f3',text FROM (SELECT 'contract _ : Bool := true'||char(10) AS text);
