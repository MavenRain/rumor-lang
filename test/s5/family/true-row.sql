-- A true law that uses a family. The rows have the form of false-row.sql, so
-- the checker does not refuse that file for the form of its rows.
INSERT INTO definitions(hash,type_hash,text) VALUES
 ('e0fc2fe8e30426e3cb7e8d323d737b438db0d7b7b347cb56889646113634f205',
  'ba3eb211bcc2e79eafe287643a446de93b28fd6b0b0a1d9ff471299559f10d88',
  'law _ (_v0 : Size) : Path (Fin 2) 1 1 := refl'||char(10)),
 ('73ac5b5614f0996a16a79a665fdc268903b7ddf0e448ff4005a161d7043a9cdf',
  'fc772af0997f22b3f3972a6e085a0b820565160b3ec338d3075956f8710c15c8',
  'law _ : Path (Fin 2) 1 1 := #e0fc2fe8e30426e3cb7e8d323d737b438db0d7b7b347cb56889646113634f205 0'||char(10));
INSERT INTO dependencies(owner,dep) VALUES
 ('73ac5b5614f0996a16a79a665fdc268903b7ddf0e448ff4005a161d7043a9cdf',
  'e0fc2fe8e30426e3cb7e8d323d737b438db0d7b7b347cb56889646113634f205');
