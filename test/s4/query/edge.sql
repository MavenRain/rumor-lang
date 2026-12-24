-- The last three names of far get 126 bytes more. The output is the row of
-- far, which then has 4194304 bytes.
UPDATE names SET name=name||hex(zeroblob(21)) WHERE id IN (SELECT id FROM names ORDER BY id DESC LIMIT 3);
SELECT '{"hash":"'||lower(hex(sha3('rumor-v1'||char(10)||text,256)))||'","type_hash":"'||lower(hex(sha3('rumor-type-v1'||char(10)||'Bool'||char(10),256)))||'","kind":"def","names":['||list||']}' FROM definitions JOIN (SELECT hash,group_concat('"'||module||'.'||name||'"',',' ORDER BY module,name) AS list FROM names WHERE hash=(SELECT hash FROM names WHERE name='far')) USING(hash);
