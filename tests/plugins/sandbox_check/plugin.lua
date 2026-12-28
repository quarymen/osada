-- io/os/package должны быть недоступны; падение = sandbox пробит
assert(io == nil, "io доступен!")
assert(os == nil, "os доступен!")
assert(package == nil, "package доступен!")
print("sandbox_check: ok")
