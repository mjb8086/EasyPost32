.\build\test-venv\Scripts\python.exe -m uvicorn fixture:app `
     --app-dir .\tests\LocalHttpServer --host 127.0.0.1 --port 8080 `
     --no-access-log --log-level info --http h11 --lifespan off