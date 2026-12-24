-- The item far gets 65531 more names, each with its history row. The answer
-- with that item is below 4 MiB. The rows of far and both are above it.
.read test/s4/query/many.sql
INSERT INTO names(module,name,hash) SELECT 'graph.flow',many.name,names.hash FROM many,names WHERE names.name='far' ORDER BY many.i;
INSERT INTO history(id,hash) SELECT id,hash FROM names WHERE id>7 ORDER BY id;
