-- The last sequence number is free. The second update needs no new row.
INSERT INTO item(key,word,type,value) VALUES ('b1','def','Bool','true'),('b2','def','Bool','false');
INSERT INTO file VALUES(1,'b','b2');
INSERT INTO step VALUES('base','b','b1');
INSERT INTO said VALUES('changed',0,'base','b','b1','b2');
