-- The current definition of each name and what it uses.
SELECT module||'.'||name,hash,type_hash,text FROM names JOIN definitions USING(hash) ORDER BY 1;
SELECT DISTINCT module||'.'||name,dep FROM names JOIN dependencies ON owner=hash ORDER BY 1,2;
