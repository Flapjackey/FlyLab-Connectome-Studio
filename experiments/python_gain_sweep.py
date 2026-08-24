def experiment(flylab):
    flylab.log("Three-point gain sweep")
    flylab.artifact("sweep", {"parameter": "model.gain", "values": [0.8, 1.0, 1.2]})
    for gain in [0.8, 1.0, 1.2]:
        flylab.set_parameter("model.gain", gain)
        print("planned gain", gain)
        flylab.run("gain-" + str(gain))
