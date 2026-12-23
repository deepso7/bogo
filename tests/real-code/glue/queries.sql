-- Prints the same on every machine: no dates, no random numbers, no plans.
create table t(id integer primary key, k int, name text, price real);
with recursive n(i) as (select 1 union all select i + 1 from n where i < 5000)
insert into t select i, i * 7919 % 1009, printf('item %05d', i * 31 % 5000), i * 1.25 / 7 from n;
create index by_k on t(k, name);
select k, count(*), round(avg(price), 6), group_concat(id, '/') from t group by k having count(*) > 4 order by k limit 40;
select name, rank() over (partition by k % 7 order by price desc) r, sum(price) over (order by id rows 3 preceding) from t where id < 60;
select a.id, b.id from t a join t b on a.k = b.k and a.id < b.id where a.k between 100 and 130 order by 1, 2;
update t set price = price * 2 where k in (select k from t where id % 11 = 0);
delete from t where name like '%7' and k > 500;
select count(*), sum(length(name)), total(price), hex(sum(id)) from t;
create virtual table f using fts5(body);
insert into f select 'the ' || name || ' costs ' || printf('%.2f', price) from t;
select rowid, highlight(f, 0, '[', ']') from f where f match 'item AND costs' order by rank, rowid limit 20;
create virtual table r using rtree(id, x0, x1, y0, y1);
insert into r select id, k, k + 5, id % 100, id % 100 + 3 from t;
select count(*), min(id), max(id) from r where x0 > 200 and x1 < 600 and y0 > 20 and y1 < 70;
select json_group_array(json_object('id', id, 'name', name)) from (select * from t order by id limit 30);
select json_extract('{"a":[1,2,{"b":[3.5,null,true]}]}', '$.a[2].b[0]'), json_type('[1]', '$[0]');
select upper(quote(x'00ff')), instr('hello world', 'o w'), replace('aXbXc', 'X', '--'), substr('abcdef', -3, 2), 7 % -3, -7 / 2, 1 << 40, 9223372036854775807 + 1;
select sin(1), exp(2), pow(2, 0.5), log(10, 1000), round(2.5), cast('12abc' as int), 1e300 * 1e10;
.mode box
select * from t order by price desc limit 5;
.mode insert
select * from t limit 5;
pragma integrity_check;
vacuum;
.dump
select * from nothing;
