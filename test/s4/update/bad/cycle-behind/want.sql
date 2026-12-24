-- Another program wrote that the old base.c uses user.x. The new file also
-- changes base.c, so the update does not read the text of the old one. Only the
-- levels show the cycle.
INSERT INTO item(key,word,type,value,a) VALUES
 ('b1','def','Bool','true',''),('b2','def','Bool','false',''),
 ('c1','def','Bool','{a}','b1'),('c2','def','Bool','{a}','b2'),('x1','def','Bool','{a}','c1');
INSERT INTO file VALUES(1,'b','b2'),(3,'c','c2');
INSERT INTO step VALUES('base','b','b1'),('base','c','c1'),('user','x','x1');
INSERT INTO verdict VALUES('STORE_INVALID','','','');
