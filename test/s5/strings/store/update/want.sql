-- One byte of the string of base.x changes, so base.x and its caller get new
-- hashes. The string of caller.mark has the old hash of base.x, but it is not
-- a use. Thus it stays as it is, and it is not in the lists of the answer.
INSERT INTO item(key,word,type,value) VALUES
 ('x1','def','Bytes 3','"a#b"'),('x2','def','Bytes 3','"a#c"');
INSERT INTO item(key,word,type,value) SELECT 'mark','def','Bytes 65','"#'||hash||'"' FROM made WHERE key='x1';
INSERT INTO item(key,word,type,value,a) VALUES
 ('top1','def','Bytes 3','{a}','x1'),('top2','def','Bytes 3','{a}','x2');
INSERT INTO file VALUES(1,'x','x2');
INSERT INTO step VALUES('base','x','x1'),('caller','mark','mark'),('caller','top','top1');
INSERT INTO said VALUES('changed',0,'base','x','x1','x2'),('affected',1,'caller','top','top1','top2');
