-- The new text of kinds has its hash, but it does not check. It uses one_arc in the place of kinds_wire.
CREATE TEMP TABLE made AS SELECT d.hash AS was, replace(d.text,(SELECT hash FROM names WHERE name='kinds_wire'),(SELECT hash FROM names WHERE name='one_arc')) AS text FROM definitions d WHERE d.hash=(SELECT hash FROM names WHERE name='kinds');
UPDATE definitions SET text=(SELECT text FROM made), hash=(SELECT lower(hex(sha3('rumor-v1'||char(10)||text,256))) FROM made) WHERE hash=(SELECT was FROM made);
UPDATE names SET hash=(SELECT lower(hex(sha3('rumor-v1'||char(10)||text,256))) FROM made) WHERE name='kinds';
